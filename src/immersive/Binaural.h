#pragma once

#include <JuceHeader.h>
#include <memory>
#include <vector>
#include <cstring>
#include "Layouts.h"
#include "mysofa.h"
#include "TonkoriHrtf.h"

/*  Tonkori Immersive, phase 5 (Build 54): the binaural monitor. docs/DESIGN-IMMERSIVE.md.

    The speaker bus's layout is played to headphones through virtual speakers. Each speaker is convolved with the
    head-related impulse responses for its direction (left and right ear), and the results are summed. LFE channels
    go to both ears unfiltered, at unity.

    - HRTF sets are AES69 (SOFA) files, read by libmysofa (BSD-3-Clause):
      - Shipped: TH Koeln's Neumann KU100 (2354 directions, 128 taps at 48 kHz, CC BY-SA 3.0;
        resources/hrtf/README.md).
      - Personal: any SimpleFreeFieldHRIR file the user imports, copied into Tonkori's HRTFs folder.
      - Loading: a set is resampled to the session's rate and loudness-normalised (libmysofa's own normalisation),
        and a direction between measurements is interpolated from its neighbours. Delays a file keeps in a field of
        their own (Data.Delay) are applied as whole samples.
    - Convolution: uniformly partitioned in the frequency domain (overlap-save) in partitions of 128 samples. Each
      speaker is transformed once and both ears accumulate in the frequency domain, so 24 speakers cost 24 FFTs and
      2 inverse FFTs a partition. The latency is one partition, 128 samples, whatever the host's block size. It is
      reported to the engine's delay compensation by the processor (BinauralProcessor.h).
    - The audio thread allocates nothing: every buffer is sized in prepare(). */

namespace tonkori::immersive::binaural
{
    //==============================================================================
    /** An HRTF set at one sample rate: a left and right impulse response for any direction. */
    class HrtfSet
    {
    public:
        virtual ~HrtfSet() = default;
        juce::String name, licence, file;
        int directions = 0;
        virtual double rate() const = 0;
        virtual int length() const = 0;
        /** The pair for a direction (ADM: azimuth positive to the left, elevation positive up, in degrees), with any
            separate delays already in the responses. */
        virtual bool filter (double azimuth, double elevation, std::vector<float>& left, std::vector<float>& right) const = 0;
    };

    struct Loaded
    {
        std::shared_ptr<const HrtfSet> set;
        juce::String error;
        bool ok() const { return set != nullptr; }
    };

    namespace detail
    {
        inline juce::String mysofaError (int e)
        {
            switch (e)
            {
                case MYSOFA_INVALID_FORMAT:       return "it is not a SOFA file (SOFA files are HDF5 files; this one isn't, or it is cut short)";
                case MYSOFA_UNSUPPORTED_FORMAT:   return "it uses a part of HDF5 that SOFA reading here does not support";
                case MYSOFA_NO_MEMORY:            return "there was not enough memory to read it";
                case MYSOFA_READ_ERROR:           return "it could not be read (it may be cut short)";
                case MYSOFA_INVALID_ATTRIBUTES:   return "it is not an HRTF set (its SOFA conventions are not SimpleFreeFieldHRIR)";
                case MYSOFA_INVALID_DIMENSIONS: case MYSOFA_INVALID_DIMENSION_LIST:
                                                  return "its dimensions are not those of an HRTF set (two ears, one response per direction)";
                case MYSOFA_INVALID_COORDINATE_TYPE: return "its positions use a coordinate type SOFA's HRTF conventions do not allow";
                case MYSOFA_ONLY_EMITTER_WITH_ECI_SUPPORTED: return "its emitters are laid out in a way HRTF sets don't use";
                case MYSOFA_ONLY_DELAYS_WITH_IR_OR_MR_SUPPORTED: return "its delays are laid out in a way HRTF sets don't use";
                case MYSOFA_ONLY_THE_SAME_SAMPLING_RATE_SUPPORTED: return "its responses are not all at one sample rate";
                case MYSOFA_RECEIVERS_WITH_RCI_SUPPORTED: case MYSOFA_RECEIVERS_WITH_CARTESIAN_SUPPORTED:
                case MYSOFA_INVALID_RECEIVER_POSITIONS: return "its two ears (receivers) are not where an HRTF set puts them";
                case MYSOFA_ONLY_SOURCES_WITH_MC_SUPPORTED: return "its source positions are laid out in a way HRTF sets don't use";
                default: break;
            }
            return "libmysofa could not read it (error " + juce::String (e) + ")";
        }

        inline juce::String attribute (MYSOFA_HRTF* h, const char* name)
        {
            for (auto* a = h != nullptr ? h->attributes : nullptr; a != nullptr; a = a->next)
                if (a->name != nullptr && std::strcmp (a->name, name) == 0 && a->value != nullptr)
                    return juce::String::fromUTF8 (a->value).trim();
            return {};
        }

        /** A set read through libmysofa's easy interface (lookup and interpolation between neighbours). */
        class SofaSet : public HrtfSet
        {
        public:
            SofaSet (MYSOFA_EASY* e, int len, double r) : easy (e), filterLength (len), sampleRate (r)
            {
                directions = e != nullptr && e->hrtf != nullptr ? (int) e->hrtf->M : 0;
            }
            ~SofaSet() override { if (easy != nullptr) mysofa_close (easy); }

            double rate() const override { return sampleRate; }
            int length() const override { return filterLength + maxDelay; }

            bool filter (double az, double el, std::vector<float>& left, std::vector<float>& right) const override
            {
                const juce::ScopedLock sl (lock);                  // libmysofa's lookup writes into the set's own buffers
                std::vector<float> l, r;
                float dl = 0, dr = 0;
                raw (az, el, l, r, dl, dr);
                if (symmetricLevels)
                {
                    // a symmetric dummy head: each ear's level made the geometric mean of its own and its mirror's
                    // (the left ear at +az and the right ear at -az); shape and timing untouched
                    std::vector<float> ml, mr;
                    float a0 = 0, b0 = 0;
                    raw (-az, el, ml, mr, a0, b0);
                    auto e = [] (const std::vector<float>& v) { double s = 0; for (auto x : v) s += (double) x * x; return s; };
                    const double eL = e (l), eR = e (r), eML = e (ml), eMR = e (mr);
                    if (eL > 0 && eR > 0 && eML > 0 && eMR > 0)
                    {
                        const float gL = (float) std::pow (eMR / eL, 0.25), gR = (float) std::pow (eML / eR, 0.25);
                        for (auto& x : l) x *= gL;
                        for (auto& x : r) x *= gR;
                    }
                }
                const int sl0 = juce::jlimit (0, maxDelay, juce::roundToInt (dl * sampleRate));
                const int sr0 = juce::jlimit (0, maxDelay, juce::roundToInt (dr * sampleRate));
                left.assign ((size_t) length(), 0.0f);
                right.assign ((size_t) length(), 0.0f);
                std::copy (l.begin(), l.end(), left.begin() + sl0);
                std::copy (r.begin(), r.end(), right.begin() + sr0);
                return true;
            }

            int maxDelay = 0;                                       // the largest separate delay, in samples
            bool symmetricLevels = false;                           // the shipped dummy head's levels mirrored (see loadShipped)

        private:
            void raw (double az, double el, std::vector<float>& l, std::vector<float>& r, float& dl, float& dr) const
            {
                const double a = juce::degreesToRadians (az), e = juce::degreesToRadians (el);
                const float x = (float) (std::cos (a) * std::cos (e)), y = (float) (std::sin (a) * std::cos (e)), z = (float) std::sin (e);
                l.assign ((size_t) filterLength, 0.0f);
                r.assign ((size_t) filterLength, 0.0f);
                mysofa_getfilter_float (easy, x, y, z, l.data(), r.data(), &dl, &dr);
            }

            MYSOFA_EASY* easy = nullptr;
            int filterLength = 0;
            double sampleRate = 0;
            juce::CriticalSection lock;
        };

        inline Loaded fromEasy (MYSOFA_EASY* easy, int len, int err, double rate, const juce::String& name, const juce::String& file)
        {
            Loaded l;
            if (easy == nullptr || len <= 0)
            {
                l.error = mysofaError (easy == nullptr ? err : MYSOFA_INVALID_DIMENSIONS);
                if (easy != nullptr) mysofa_close (easy);
                return l;
            }
            auto s = std::make_shared<SofaSet> (easy, len, rate);
            s->name = name;
            s->file = file;
            s->licence = attribute (easy->hrtf, "License");
            if (s->licence.isEmpty()) s->licence = "none stated in the file";
            // separate delays (Data.Delay), in samples at this rate
            float most = 0;
            if (easy->hrtf != nullptr)
                for (unsigned i = 0; i < easy->hrtf->DataDelay.elements; ++i) most = std::max (most, easy->hrtf->DataDelay.values[i]);
            s->maxDelay = juce::jlimit (0, 4096, (int) std::ceil (most * rate));
            l.set = s;
            return l;
        }
    }

    /** Reads a SOFA file at a sample rate. On failure, error says why, in words. */
    inline Loaded loadSofa (const juce::File& f, double rate)
    {
        if (! f.existsAsFile()) return { nullptr, "the file is not there" };
        if (f.getSize() == 0) return { nullptr, "the file is empty" };
        int len = 0, err = 0;
        auto* easy = mysofa_open (f.getFullPathName().toRawUTF8(), (float) rate, &len, &err);
        return detail::fromEasy (easy, len, err, rate, f.getFileNameWithoutExtension(), f.getFullPathName());
    }

    inline Loaded loadSofaData (const void* data, size_t size, const juce::String& name, double rate)
    {
        if (data == nullptr || size == 0) return { nullptr, "there is no data" };
        int len = 0, err = 0;
        auto* easy = mysofa_open_data ((const char*) data, (long) size, (float) rate, &len, &err);
        return detail::fromEasy (easy, len, err, rate, name, {});
    }

    //==============================================================================
    /** A pair of unit impulses (optionally delayed): for tests, and as a bypass with the same latency. */
    class DiracSet : public HrtfSet
    {
    public:
        DiracSet (double r, int dl, int dr) : sampleRate (r), delayL (dl), delayR (dr) { name = "Dirac"; licence = "none needed"; directions = 1; }
        double rate() const override { return sampleRate; }
        int length() const override { return std::max (delayL, delayR) + 1; }
        bool filter (double, double, std::vector<float>& l, std::vector<float>& r) const override
        {
            l.assign ((size_t) length(), 0.0f);
            r.assign ((size_t) length(), 0.0f);
            l[(size_t) delayL] = 1.0f;
            r[(size_t) delayR] = 1.0f;
            return true;
        }
    private:
        double sampleRate;
        int delayL, delayR;
    };

    inline std::shared_ptr<const HrtfSet> diracSet (double rate, int delayLeft = 0, int delayRight = 0)
    {
        return std::make_shared<DiracSet> (rate, juce::jmax (0, delayLeft), juce::jmax (0, delayRight));
    }

    /** The first sample whose size reaches a tenth of the response's peak (the onset, for interaural time differences). */
    inline int onsetSample (const float* x, int n, float ratio = 0.1f)
    {
        float peak = 0;
        for (int i = 0; i < n; ++i) peak = std::max (peak, std::abs (x[i]));
        if (peak <= 0) return -1;
        for (int i = 0; i < n; ++i)
            if (std::abs (x[i]) >= ratio * peak) return i;
        return -1;
    }

    //==============================================================================
    /** Speaker feeds in, two ears out. prepare() on the message thread; process() on the audio thread. */
    class Renderer
    {
    public:
        static constexpr int partition = 128;
        static constexpr int fftOrder = 8;                         // 256 = 2 * partition
        static constexpr int fftSize = 1 << fftOrder;
        static constexpr int bins = partition + 1;

        int latency() const { return partition; }
        int speakers() const { return (int) feeds.size(); }

        juce::Result prepare (const Layout& layout, const HrtfSet& set, double rate)
        {
            juce::ignoreUnused (rate);
            if (layout.speakers.empty()) return juce::Result::fail ("the layout has no speakers");
            fft = std::make_unique<juce::dsp::FFT> (fftOrder);
            // the inverse's scale (normalising by the transform size or not, by platform): measured, not assumed
            {
                std::vector<float> t ((size_t) fftSize * 2, 0.0f);
                t[0] = 1.0f;
                fft->performRealOnlyForwardTransform (t.data(), true);
                fft->performRealOnlyInverseTransform (t.data());
                inverseScale = t[0] != 0.0f ? 1.0f / t[0] : 1.0f;
            }
            const int len = std::max (1, set.length());
            parts = (len + partition - 1) / partition;
            feeds.assign (layout.speakers.size(), {});
            std::vector<float> l, r, buf ((size_t) fftSize * 2);
            for (size_t s = 0; s < layout.speakers.size(); ++s)
            {
                auto& f = feeds[s];
                const auto& sp = layout.speakers[s];
                if (sp.lfe)
                {
                    l.assign (1, 1.0f);                            // LFE: both ears, unfiltered, at unity
                    r.assign (1, 1.0f);
                }
                else if (! set.filter (sp.azimuth, sp.elevation, l, r))
                    return juce::Result::fail ("the HRTF set has no response for " + sp.label);
                f.hl.assign ((size_t) (parts * bins * 2), 0.0f);
                f.hr.assign ((size_t) (parts * bins * 2), 0.0f);
                for (int p = 0; p < parts; ++p)
                {
                    for (int ear = 0; ear < 2; ++ear)
                    {
                        const auto& h = ear == 0 ? l : r;
                        std::fill (buf.begin(), buf.end(), 0.0f);
                        for (int k = 0; k < partition; ++k)
                        {
                            const int i = p * partition + k;
                            if (i < (int) h.size()) buf[(size_t) k] = h[(size_t) i];
                        }
                        fft->performRealOnlyForwardTransform (buf.data(), true);
                        auto& dst = ear == 0 ? f.hl : f.hr;
                        std::copy (buf.begin(), buf.begin() + bins * 2, dst.begin() + p * bins * 2);
                    }
                }
                f.fdl.assign ((size_t) (parts * bins * 2), 0.0f);
                f.input.assign ((size_t) fftSize, 0.0f);
            }
            work.assign ((size_t) fftSize * 2, 0.0f);
            accL.assign ((size_t) bins * 2, 0.0f);
            accR.assign ((size_t) bins * 2, 0.0f);
            outL.assign ((size_t) partition, 0.0f);
            outR.assign ((size_t) partition, 0.0f);
            reset();
            return juce::Result::ok();
        }

        void reset()
        {
            for (auto& f : feeds)
            {
                std::fill (f.fdl.begin(), f.fdl.end(), 0.0f);
                std::fill (f.input.begin(), f.input.end(), 0.0f);
            }
            std::fill (outL.begin(), outL.end(), 0.0f);
            std::fill (outR.begin(), outR.end(), 0.0f);
            head = 0;
            pos = 0;
        }

        /** in: one pointer per speaker (missing channels count as silent). The ears are written, not added to. */
        void process (const float* const* in, int numIn, float* left, float* right, int n)
        {
            if (feeds.empty() || fft == nullptr)
            {
                juce::FloatVectorOperations::clear (left, n);
                juce::FloatVectorOperations::clear (right, n);
                return;
            }
            int done = 0;
            while (done < n)
            {
                const int take = std::min (n - done, partition - pos);
                for (size_t s = 0; s < feeds.size(); ++s)
                {
                    float* dst = feeds[s].input.data() + partition + pos;
                    if ((int) s < numIn && in[s] != nullptr) std::copy (in[s] + done, in[s] + done + take, dst);
                    else std::fill (dst, dst + take, 0.0f);
                }
                std::copy (outL.begin() + pos, outL.begin() + pos + take, left + done);
                std::copy (outR.begin() + pos, outR.begin() + pos + take, right + done);
                pos += take;
                done += take;
                if (pos == partition)
                {
                    runPartition();
                    pos = 0;
                }
            }
        }

    private:
        struct Feed
        {
            std::vector<float> hl, hr;     // parts x bins, interleaved complex
            std::vector<float> fdl;        // the frequency-domain delay line: parts x bins
            std::vector<float> input;      // the last two partitions of input (overlap-save)
        };
        std::vector<Feed> feeds;
        std::unique_ptr<juce::dsp::FFT> fft;
        std::vector<float> work, accL, accR, outL, outR;
        float inverseScale = 1.0f;
        int parts = 1, head = 0, pos = 0;

        static void multiplyAdd (float* acc, const float* x, const float* h)
        {
            for (int b = 0; b < bins; ++b)
            {
                const float xr = x[2 * b], xi = x[2 * b + 1], hr = h[2 * b], hi = h[2 * b + 1];
                acc[2 * b]     += xr * hr - xi * hi;
                acc[2 * b + 1] += xr * hi + xi * hr;
            }
        }

        void runPartition()
        {
            head = (head + parts - 1) % parts;                     // the newest spectrum goes in front
            std::fill (accL.begin(), accL.end(), 0.0f);
            std::fill (accR.begin(), accR.end(), 0.0f);
            for (auto& f : feeds)
            {
                std::copy (f.input.begin(), f.input.end(), work.begin());
                std::fill (work.begin() + fftSize, work.end(), 0.0f);
                fft->performRealOnlyForwardTransform (work.data(), true);
                std::copy (work.begin(), work.begin() + bins * 2, f.fdl.begin() + head * bins * 2);
                std::copy (f.input.begin() + partition, f.input.end(), f.input.begin());   // this partition becomes the previous one
                for (int p = 0; p < parts; ++p)
                {
                    const float* x = f.fdl.data() + ((head + p) % parts) * bins * 2;
                    multiplyAdd (accL.data(), x, f.hl.data() + p * bins * 2);
                    multiplyAdd (accR.data(), x, f.hr.data() + p * bins * 2);
                }
            }
            inverse (accL, outL);
            inverse (accR, outR);
        }

        void inverse (const std::vector<float>& acc, std::vector<float>& out)
        {
            std::fill (work.begin(), work.end(), 0.0f);
            std::copy (acc.begin(), acc.end(), work.begin());
            fft->performRealOnlyInverseTransform (work.data());
            for (int k = 0; k < partition; ++k)
            {
                const float v = work[(size_t) (partition + k)] * inverseScale;   // overlap-save: the second half is clean
                out[(size_t) k] = std::abs (v) < 1.0e-30f ? 0.0f : v;
            }
        }
    };

    //==============================================================================
    /** The shipped set's bytes (TH Koeln's KU100, embedded in the app: resources/hrtf). */
    inline void shippedData (juce::MemoryBlock& m)
    {
        int size = 0;
        if (auto* d = TonkoriHrtf::getNamedResource (TonkoriHrtf::namedResourceList[0], size))
            m.replaceAll (d, (size_t) size);
    }

    inline Loaded loadShipped (double rate)
    {
        juce::MemoryBlock m;
        shippedData (m);
        auto l = loadSofaData (m.getData(), m.getSize(), "TH Koeln KU100", rate);
        if (l.ok())
        {
            auto s = std::const_pointer_cast<HrtfSet> (l.set);
            s->name = "TH Koeln KU100 (Neumann KU100 dummy head, B. Bernschuetz)";
            // The KU100 is symmetric; the measurement's level differences between mirror directions (1.0 dB between
            // the ears straight ahead, 2.0 dB at 30 degrees up) are measurement error, so they are evened out.
            // Personal sets are left as they are: real heads are not symmetric.
            if (auto* sofa = dynamic_cast<detail::SofaSet*> (s.get())) sofa->symmetricLevels = true;
        }
        return l;
    }

    //==============================================================================
    /** The HRTF sets to choose from: the shipped one, then the personal ones imported into the HRTFs folder. */
    class Library
    {
    public:
        explicit Library (juce::File f) : folder (std::move (f)) {}

        static juce::String shippedName() { return "TH Koeln KU100"; }

        /** Where personal sets are kept (Tonkori's application data, HRTFs); the self-test points it elsewhere. */
        static juce::File& defaultFolder()
        {
            static juce::File f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                     #if JUCE_MAC
                                      .getChildFile ("Application Support")
                                     #endif
                                      .getChildFile ("Tonkori DAW").getChildFile ("HRTFs");
            return f;
        }

        juce::StringArray names() const
        {
            juce::StringArray n { shippedName() };
            auto files = folder.findChildFiles (juce::File::findFiles, false, "*.sofa");
            files.sort();
            for (auto& f : files) n.add (f.getFileNameWithoutExtension());
            return n;
        }

        /** The name a SOFA file is kept under once imported. */
        static juce::String nameFor (const juce::File& sofa)
        {
            auto name = juce::File::createLegalFileName (sofa.getFileNameWithoutExtension().trim());
            return name.isEmpty() || name == shippedName() ? juce::String ("Personal HRTF") : name;
        }

        /** Checks a SOFA file and copies it in; nothing changes if it can't be read as an HRTF set. */
        juce::Result import (const juce::File& sofa) const
        {
            auto check = loadSofa (sofa, 48000.0);
            if (! check.ok()) return juce::Result::fail (sofa.getFileName() + " can't be used: " + check.error + ".");
            const auto name = nameFor (sofa);
            if (! folder.createDirectory()) return juce::Result::fail ("The HRTFs folder could not be made: " + folder.getFullPathName());
            const auto dest = folder.getChildFile (name + ".sofa");
            juce::TemporaryFile tmp (dest);
            if (! sofa.copyFileTo (tmp.getFile()) || ! tmp.overwriteTargetFileWithTemporary())
                return juce::Result::fail ("It could not be copied into " + folder.getFullPathName());
            return juce::Result::ok();
        }

        Loaded load (const juce::String& name, double rate) const
        {
            if (name.isEmpty() || name == shippedName()) return loadShipped (rate);
            const auto f = folder.getChildFile (juce::File::createLegalFileName (name) + ".sofa");
            if (! f.existsAsFile()) return { nullptr, "there is no HRTF set called " + name + " in " + folder.getFullPathName() };
            return loadSofa (f, rate);
        }

        juce::File folder;
    };
}
