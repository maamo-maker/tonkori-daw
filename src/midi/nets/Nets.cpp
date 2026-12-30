#include "midi/nets/Nets.h"
#include <Eigen/Core>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#if TONKORI_MIDI_NETS_INSIDE
 #include "TonkoriMidiNets.h"
#endif

namespace tonkori::a2m::nets
{
    using Mat = Eigen::Matrix<float, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>;
    using Row = Eigen::Matrix<float, 1, Eigen::Dynamic>;
    using Map = Eigen::Map<const Mat>;

    /*  The file: "TKN1", how many tables, then for each its name (a length and the letters), its number of dimensions,
        the dimensions, and the values as 16-bit floats. A convolution's table is height x width x in x out, with the
        batch normalisation already multiplied in, and its offsets stand beside it (name + "/b"). */
    class Weights
    {
    public:
        struct Table { std::vector<int> dims; std::vector<float> v; };

        Weights (const void* file, std::size_t bytes)
        {
            const auto* p = static_cast<const unsigned char*> (file);
            const auto* const end = p + bytes;
            const auto number = [&]() -> std::uint32_t
            {
                if (end - p < 4) { p = end; return 0; }
                std::uint32_t n; std::memcpy (&n, p, 4); p += 4; return n;
            };
            if (file == nullptr || bytes < 8 || std::memcmp (p, "TKN1", 4) != 0) return;
            p += 4;
            const auto count = number();
            for (std::uint32_t t = 0; t < count; ++t)
            {
                const auto letters = number();
                if ((std::size_t) (end - p) < letters) return;
                std::string name (reinterpret_cast<const char*> (p), letters);
                p += letters;
                Table table;
                std::size_t size = 1;
                const auto rank = number();
                if (rank > 4) return;
                for (std::uint32_t d = 0; d < rank; ++d) { table.dims.push_back ((int) number()); size *= (std::size_t) table.dims.back(); }
                if ((std::size_t) (end - p) < size * 2) return;
                table.v.resize (size);
                for (std::size_t i = 0; i < size; ++i, p += 2) { std::uint16_t h; std::memcpy (&h, p, 2); table.v[i] = Eigen::numext::bit_cast<Eigen::half> (h); }
                tables.emplace (std::move (name), std::move (table));
            }
            good = tables.size() == count && count > 0;
        }

        const Table& operator[] (const char* name) const { static const Table none; const auto it = tables.find (name); return it != tables.end() ? it->second : none; }
        bool good = false;

        /** Everything a network needs is there, with the sizes it needs. */
        bool has (std::initializer_list<const char*> names) const
        {
            for (auto* n : names) if ((*this)[n].v.empty()) return false;
            return good;
        }

    private:
        std::map<std::string, Table> tables;
    };

    namespace
    {
        /** Frames x bands x channels, one after another. */
        struct Field
        {
            int t = 0, f = 0, c = 0;
            std::vector<float> v;
            Field() = default;
            Field (int frames, int bands, int channels) : t (frames), f (bands), c (channels), v ((std::size_t) frames * (std::size_t) bands * (std::size_t) channels) {}
            float* at (int frame, int band) { return v.data() + ((std::size_t) frame * (std::size_t) f + (std::size_t) band) * (std::size_t) c; }
            const float* at (int frame, int band) const { return v.data() + ((std::size_t) frame * (std::size_t) f + (std::size_t) band) * (std::size_t) c; }
        };

        /** A convolution and its offsets, then what is under 0 cut (or not). The frames are padded with silence as the
            training did; the bands too unless `narrow`. Each output is one row of a matrix product, so the work is Eigen's. */
        void convolve (const float* in, int T, int F, const Weights& w, const std::string& name, Field& out, int stride = 1, int apart = 1, bool narrow = false, bool cut = true)
        {
            const auto& k = w[name.c_str()];
            const auto& b = w[(name + "/b").c_str()];
            const int kt = k.dims[0], kf = k.dims[1], ci = k.dims[2], co = k.dims[3], reach = (kf - 1) * apart;
            const int padF = narrow ? 0 : stride > 1 ? stride : reach / 2, padT = kt / 2, bandsOut = narrow ? F - reach : (F + stride - 1) / stride;
            out = Field (T, bandsOut, co);
            const Map kernel (k.v.data(), kt * kf * ci, co);
            const Eigen::Map<const Row> offset (b.v.data(), co);
            const int frames = 8;                                          // gathered and multiplied together
            Mat gathered (frames * bandsOut, kt * kf * ci), made;
            for (int t0 = 0; t0 < T; t0 += frames)
            {
                const int n = std::min (frames, T - t0);
                for (int t = 0; t < n; ++t)
                    for (int f = 0; f < bandsOut; ++f)
                    {
                        float* to = gathered.data() + (std::size_t) (t * bandsOut + f) * (std::size_t) (kt * kf * ci);
                        for (int a = 0; a < kt; ++a)
                        {
                            const int tt = t0 + t + a - padT;
                            for (int c = 0; c < kf; ++c, to += ci)
                            {
                                const int ff = f * stride + c * apart - padF;
                                if (tt < 0 || tt >= T || ff < 0 || ff >= F) std::memset (to, 0, sizeof (float) * (std::size_t) ci);
                                else std::memcpy (to, in + ((std::size_t) tt * (std::size_t) F + (std::size_t) ff) * (std::size_t) ci, sizeof (float) * (std::size_t) ci);
                            }
                        }
                    }
                Eigen::Map<Mat> y (out.at (t0, 0), n * bandsOut, co);
                y.noalias() = gathered.topRows (n * bandsOut) * kernel;
                y.rowwise() += offset;
                if (cut) y = y.cwiseMax (0.0f);
            }
        }

        /** A gated recurrent unit over the frames, for `rows` voices side by side. In: frames of rows x channels. */
        void remember (const std::vector<float>& in, int T, int rows, const Weights& w, const std::string& name, bool backwards, std::vector<float>& out)
        {
            const auto& a = w[(name + "/w").c_str()];
            const auto& u = w[(name + "/u").c_str()];
            const auto& b = w[(name + "/b").c_str()];
            const int ci = a.dims[0], h = u.dims[0];
            const Map A (a.v.data(), ci, 3 * h), U (u.v.data(), h, 3 * h);
            const Eigen::Map<const Row> B (b.v.data(), 3 * h);
            out.resize ((std::size_t) T * (std::size_t) rows * (std::size_t) h);
            Mat state = Mat::Zero (rows, h), x (rows, 3 * h), s (rows, 3 * h);
            const auto gate = [] (const auto& v) { return ((-v).array().exp() + 1.0f).inverse(); };
            for (int i = 0; i < T; ++i)
            {
                const int t = backwards ? T - 1 - i : i;
                x.noalias() = Map (in.data() + (std::size_t) t * (std::size_t) (rows * ci), rows, ci) * A;
                x.rowwise() += B;
                s.noalias() = state * U;
                const Mat r = gate (x.leftCols (h) + s.leftCols (h)), z = gate (x.middleCols (h, h) + s.middleCols (h, h));
                const Mat c = (x.rightCols (h).array() + r.array() * s.rightCols (h).array()).tanh();
                state = z.array() * state.array() + (1.0f - z.array()) * c.array();
                Eigen::Map<Mat> (out.data() + (std::size_t) t * (std::size_t) (rows * h), rows, h) = state;
            }
        }

        /** The highest of every three bands. */
        Field thirds (const Field& x)
        {
            Field y (x.t, x.f / 3, x.c);
            for (int t = 0; t < x.t; ++t)
                for (int f = 0; f < y.f; ++f)
                {
                    const float *a = x.at (t, 3 * f), *b = x.at (t, 3 * f + 1), *c = x.at (t, 3 * f + 2);
                    float* to = y.at (t, f);
                    for (int i = 0; i < x.c; ++i) to[i] = std::max (a[i], std::max (b[i], c[i]));
                }
            return y;
        }

        void add (Field& to, const Field& x) { for (std::size_t i = 0; i < to.v.size(); ++i) to.v[i] += x.v[i]; }
        float chance (float v) { return 1.0f / (1.0f + std::exp (-v)); }
    }

    //==============================================================================
    Notes::Notes (const void* file, std::size_t bytes) : w (std::make_unique<Weights> (file, bytes)) {}
    Notes::~Notes() = default;
    bool Notes::ok() const { return w->has ({ "a", "a/b", "b", "b/b", "c12", "c12/b", "c7", "c7/b", "c19", "c19/b", "d", "d/b", "e", "e/b", "f/w", "f/u", "f/b", "g/w", "g/u", "g/b", "o/w", "o/b" }); }

    void Notes::hear (const float* in, int T, float* out) const
    {
        Field y, z, part;
        convolve (in, T, bands, *w, "a", y, 3);
        convolve (y.v.data(), T, keys, *w, "b", z);
        add (y, z);
        // the keys a fifth, an octave and an octave and a fifth away: where a note's own harmonics are mistaken for others
        convolve (y.v.data(), T, keys, *w, "c12", z, 1, 12);
        convolve (y.v.data(), T, keys, *w, "c7", part, 1, 7);
        add (z, part);
        convolve (y.v.data(), T, keys, *w, "c19", part, 1, 19);
        add (z, part);
        add (y, z);
        convolve (y.v.data(), T, keys, *w, "d", z);
        add (y, z);
        convolve (y.v.data(), T, keys, *w, "e", z);
        add (y, z);
        std::vector<float> before, after;
        remember (y.v, T, keys, *w, "f", false, before);
        remember (y.v, T, keys, *w, "g", true, after);
        const auto& o = (*w)["o/w"];
        const auto& b = (*w)["o/b"];
        const int h = o.dims[0] / 2, rows = T * keys;
        const Map O (o.v.data(), 2 * h, answers);
        Eigen::Map<Mat> y5 (out, rows, answers);
        y5.noalias() = Map (before.data(), rows, h) * O.topRows (h);
        y5.noalias() += Map (after.data(), rows, h) * O.bottomRows (h);
        y5.rowwise() += Eigen::Map<const Row> (b.v.data(), answers);
        for (int i = 0; i < rows; ++i)
        {
            float* a = out + (std::size_t) i * answers;
            a[0] = chance (a[0]); a[1] = chance (a[1]); a[2] = chance (a[2]); a[4] = chance (a[4]);
            a[3] = std::min (1.0f, std::max (0.0f, a[3]));
        }
    }

    //==============================================================================
    Drums::Drums (const void* file, std::size_t bytes) : w (std::make_unique<Weights> (file, bytes)) {}
    Drums::~Drums() = default;
    bool Drums::ok() const { return w->has ({ "a", "a/b", "b", "b/b", "c", "c/b", "d", "d/b", "e", "e/b", "f/w", "f/u", "f/b", "g/w", "g/u", "g/b", "o/w", "o/b", "v/w", "v/b" }); }

    void Drums::hear (const float* in, int T, float* out) const
    {
        Field x, y;
        convolve (in, T, bands, *w, "a", x);
        convolve (x.v.data(), T, x.f, *w, "b", y);
        x = thirds (y);
        convolve (x.v.data(), T, x.f, *w, "c", y);
        convolve (y.v.data(), T, y.f, *w, "d", x);
        y = thirds (x);
        convolve (y.v.data(), T, y.f, *w, "e", x, 1, 1, true);             // all the bands into one
        std::vector<float> before, after;
        remember (x.v, T, 1, *w, "f", false, before);
        remember (x.v, T, 1, *w, "g", true, after);
        const auto both = [&] (const char* table, const char* offsets, int first)
        {
            const auto& o = (*w)[table];
            const int h = o.dims[0] / 2;
            const Map O (o.v.data(), 2 * h, kinds);
            Mat a = Map (before.data(), T, h) * O.topRows (h) + Map (after.data(), T, h) * O.bottomRows (h);
            a.rowwise() += Eigen::Map<const Row> ((*w)[offsets].v.data(), kinds);
            for (int t = 0; t < T; ++t)
                for (int k = 0; k < kinds; ++k) out[t * answers + first + k] = first == 0 ? chance (a (t, k)) : std::min (1.0f, std::max (0.0f, a (t, k)));
        };
        both ("o/w", "o/b", 0);
        both ("v/w", "v/b", kinds);
    }

   #if TONKORI_MIDI_NETS_INSIDE
    const Notes& Notes::shared() { static const Notes n (TonkoriMidiNets::notes_tkn, (std::size_t) TonkoriMidiNets::notes_tknSize); return n; }
    const Drums& Drums::shared() { static const Drums d (TonkoriMidiNets::drums_tkn, (std::size_t) TonkoriMidiNets::drums_tknSize); return d; }
   #endif
}
