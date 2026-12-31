#include "StemNet.h"
#include "model.hpp"
#include "ggml.h"
#include "ggml-alloc.h"
#include "ggml-backend.h"
#include "ggml-cpu.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <mutex>
#include <vector>

namespace tonkori::stems
{
    namespace
    {
        using T = ggml_tensor*;
        using demucscpp::demucs_model;

        /** A model's weights in the order the graph asks for them, where they are used. Several graphs on the processors share them. */
        struct Weights
        {
            ggml_context* store = nullptr;
            ggml_backend_buffer_t held = nullptr;
            std::vector<T> all;

            ~Weights()
            {
                if (held != nullptr) ggml_backend_buffer_free (held);
                if (store != nullptr) ggml_free (store);
            }
        };

        struct Net : public StemNet
        {
            std::vector<ggml_backend_t> backends;
            std::shared_ptr<Weights> weights;
            size_t next = 0;                                                 // which of them is asked for now
            ggml_context* ctx = nullptr;                                     // the graph
            ggml_backend_sched_t sched = nullptr;
            ggml_cgraph* graph = nullptr;
            T x = nullptr, xt = nullptr, outX = nullptr, outT = nullptr;
            std::vector<std::pair<T, std::vector<float>>> filled;            // what is to be written into the weights once they have a place
            std::mutex turn;
            const std::atomic<bool>* stop = nullptr;
            std::string name;
            size_t bytes = 0;

            ~Net() override
            {
                if (sched != nullptr) ggml_backend_sched_free (sched);
                if (ctx != nullptr) ggml_free (ctx);
                weights = nullptr;                                            // (before what they are held by)
                for (auto b : backends) ggml_backend_free (b);
            }
            std::string device() const override { return name; }
            size_t working() const override { return bytes; }

            //==============================================================================
            // the weights, each laid out as the products want it. (`fill` is asked only where they are not there yet.)
            T keep (int64_t a, int64_t b, const std::function<void (float*)>& fill)
            {
                if (next < weights->all.size()) return weights->all[next++];
                T t = ggml_new_tensor_2d (weights->store, GGML_TYPE_F32, a, b);
                std::vector<float> v ((size_t) (a * b));
                fill (v.data());
                filled.emplace_back (t, std::move (v));
                weights->all.push_back (t);
                ++next;
                return t;
            }
            template <typename V> T vec (const V& w) { return keep ((int64_t) w.size(), 1, [&w] (float* v) { std::copy (w.data(), w.data() + w.size(), v); }); }
            /** Of a convolution, w (output, input, place): for each output the inputs of its first place, then those of the next. */
            template <typename W> T conv (long out, long in, long places, const W& w)
            {
                return keep (in * places, out, [&] (float* v) { for (long o = 0; o < out; ++o) for (long k = 0; k < places; ++k) for (long i = 0; i < in; ++i) v[i + in * (k + places * o)] = w (o, i, k); });
            }
            T conv (const Eigen::Tensor3dXf& w) { return conv (w.dimension (0), w.dimension (1), w.dimension (2), w); }
            /** Of one over pitch and time, the part of one step of time. */
            T conv2 (const Eigen::Tensor4dXf& w, long time) { return conv (w.dimension (0), w.dimension (1), w.dimension (2), [&w, time] (long o, long i, long k) { return w (o, i, k, time); }); }
            /** Of a transposed one, w (input, output, place): for each place and output, the inputs. */
            template <typename W> T back (long in, long out, long places, const W& w)
            {
                return keep (in, out * places, [&] (float* v) { for (long k = 0; k < places; ++k) for (long o = 0; o < out; ++o) for (long i = 0; i < in; ++i) v[i + in * (o + out * k)] = w (i, o, k); });
            }
            T matrix (const Eigen::MatrixXf& w)                               // (output, input)
            {
                return keep (w.cols(), w.rows(), [&w] (float* v) { for (long o = 0; o < w.rows(); ++o) for (long i = 0; i < w.cols(); ++i) v[i + w.cols() * o] = w (o, i); });
            }

            //==============================================================================
            // the parts. Everywhere the first dimension is the channels
            T add (T a, T b)       { return ggml_add (ctx, a, b); }
            T mul (T a, T b)       { return ggml_mul (ctx, a, b); }
            T solid (T a)          { return ggml_is_contiguous (a) ? a : ggml_cont (ctx, a); }
            T part (T a, int dim, int64_t from, int64_t n)
            {
                int64_t ne[3] = { a->ne[0], a->ne[1], a->ne[2] };
                ne[dim] = n;
                return ggml_view_3d (ctx, a, ne[0], ne[1], ne[2], a->nb[1], a->nb[2], (size_t) from * a->nb[dim]);
            }
            T pad (T a, int dim, int before, int after)
            {
                if (before == 0 && after == 0) return a;
                int p[6] = { 0, 0, 0, 0, 0, 0 };
                p[2 * dim] = before; p[2 * dim + 1] = after;
                return ggml_pad_ext (ctx, a, p[0], p[1], p[2], p[3], p[4], p[5], 0, 0);
            }
            /** Mean out, spread to one, over the first dimension; the spread as of a sample (n - 1), as demucs.cpp has it. */
            T even (T a)
            {
                const double n = (double) a->ne[0], k = (n - 1.0) / n;
                return ggml_scale (ctx, ggml_norm (ctx, a, (float) (1.0e-5 * k)), (float) std::sqrt (k));
            }
            T layerNorm (T a, T w, T b) { return add (mul (even (a), w), b); }
            /** Over all but the last dimension at once. */
            T groupNorm (T a, T w, T b)
            {
                T n = even (ggml_reshape_3d (ctx, solid (a), a->ne[0] * a->ne[1], a->ne[2], 1));
                return add (mul (ggml_reshape_3d (ctx, n, a->ne[0], a->ne[1], a->ne[2]), w), b);
            }
            T glu (T a) { const auto h = a->ne[0] / 2; return mul (ggml_sigmoid (ctx, part (a, 0, h, h)), part (a, 0, 0, h)); }
            T gelu (T a) { return ggml_gelu_erf (ctx, a); }
            T one (T a, T w, T b) { return add (ggml_mul_mat (ctx, w, solid (a)), b); }
            /** Three places along `dim`, `step` apart. */
            T three (T a, int dim, int step, T w, T b)
            {
                const auto n = a->ne[dim];
                T p = pad (a, dim, step, step);
                T side = ggml_concat (ctx, ggml_concat (ctx, part (p, dim, 0, n), part (p, dim, step, n), 0), part (p, dim, 2 * step, n), 0);
                return one (side, w, b);
            }
            /** Eight places, four apart, over the second dimension: each block of four beside the next. */
            T down (T a, T w, T b)
            {
                const auto l = a->ne[1];
                const int64_t n = (l - 4 + 3) / 4 + 1;                       // (rounded up: what is missing at the end is silence)
                T p = solid (pad (a, 1, 2, (int) (4 * (n + 1) - l - 2)));
                T blocks = ggml_reshape_3d (ctx, p, 4 * a->ne[0], n + 1, a->ne[2]);
                return gelu (one (ggml_concat (ctx, part (blocks, 1, 0, n), part (blocks, 1, 1, n), 0), w, b));
            }
            /** And back: each place gives eight, which overlap by four. `length`: what is wanted of it, from the third on. */
            T up (T a, T w, T b, int64_t length, bool last)
            {
                const auto out = b->ne[0], n = a->ne[1];
                T m = ggml_mul_mat (ctx, w, solid (a));                       // [8 out, n, .]
                T sum = add (pad (part (m, 0, 0, 4 * out), 1, 0, 1), pad (part (m, 0, 4 * out, 4 * out), 1, 1, 0));
                T y = add (ggml_reshape_3d (ctx, sum, out, 4 * (n + 1), a->ne[2]), b);
                return part (last ? y : gelu (y), 1, 2, length);
            }
            T turned (T a) { return ggml_cont (ctx, ggml_permute (ctx, a, 0, 2, 1, 3)); }           // [C, pitch, time] <-> [C, time, pitch]

            /** The two small steps to the side inside every layer: [C, time, .]. */
            T aside (const demucs_model& m, T y, int f, int e, int l)
            {
                for (int i = 0; i < 2; ++i)
                {
                    T h = three (y, 1, i + 1, conv (m.dconv_layers_0_conv1d_weight[f][e][l][i]), vec (m.dconv_layers_0_conv1d_bias[f][e][l][i]));
                    h = gelu (groupNorm (h, vec (m.dconv_layers_1_groupnorm_weight[f][e][l][i]), vec (m.dconv_layers_1_groupnorm_bias[f][e][l][i])));
                    h = one (h, conv (m.dconv_layers_3_conv1d_weight[f][e][l][i]), vec (m.dconv_layers_3_conv1d_bias[f][e][l][i]));
                    h = glu (groupNorm (h, vec (m.dconv_layers_4_groupnorm_weight[f][e][l][i]), vec (m.dconv_layers_4_groupnorm_bias[f][e][l][i])));
                    y = add (mul (h, vec (m.dconv_layers_6_scale[f][e][l][i])), y);
                }
                return y;
            }
            T freqDown (const demucs_model& m, T a, int l)                    // [C, pitch, time]
            {
                T y = turned (down (a, conv (m.encoder_conv_weight[l]), vec (m.encoder_conv_bias[l])));
                y = aside (m, y, 0, 0, l);
                return turned (glu (one (y, conv (m.encoder_rewrite_weight[l]), vec (m.encoder_rewrite_bias[l]))));
            }
            T timeDown (const demucs_model& m, T a, int l)                    // [C, time]
            {
                T y = aside (m, down (a, conv (m.tencoder_conv_weight[l]), vec (m.tencoder_conv_bias[l])), 1, 0, l);
                return glu (one (y, conv (m.tencoder_rewrite_weight[l]), vec (m.tencoder_rewrite_bias[l])));
            }
            T freqUp (const demucs_model& m, T a, T skip, int l)
            {
                a = add (solid (a), skip);
                const auto f = a->ne[1], t = a->ne[2];
                // pitch beside pitch, and the three steps of time added up
                T p = pad (a, 1, 1, 1);
                T side = pad (ggml_concat (ctx, ggml_concat (ctx, part (p, 1, 0, f), part (p, 1, 1, f), 0), part (p, 1, 2, f), 0), 2, 1, 1);
                T y = nullptr;
                for (int k = 0; k < 3; ++k) { T s = ggml_mul_mat (ctx, conv2 (m.decoder_rewrite_weight[l], k), part (side, 2, k, t)); y = y == nullptr ? s : add (y, s); }
                y = turned (glu (add (y, vec (m.decoder_rewrite_bias[l]))));
                y = turned (aside (m, y, 0, 1, 3 - l));
                const auto& w = m.decoder_conv_tr_weight[l];
                return up (y, back (w.dimension (0), w.dimension (1), w.dimension (2), [&w] (long i, long o, long k) { return w (i, o, k, 0); }), vec (m.decoder_conv_tr_bias[l]), 4 * f, l == 3);
            }
            T timeUp (const demucs_model& m, T a, T skip, int l, int64_t length)
            {
                T y = three (add (solid (a), skip), 1, 1, conv (m.tdecoder_rewrite_weight[l]), vec (m.tdecoder_rewrite_bias[l]));
                y = aside (m, glu (y), 1, 1, 3 - l);
                const auto& w = m.tdecoder_conv_tr_weight[l];
                return up (y, back (w.dimension (0), w.dimension (1), w.dimension (2), w), vec (m.tdecoder_conv_tr_bias[l]), length, l == 3);
            }

            //==============================================================================
            // the transformer in the middle
            struct Attends { const Eigen::MatrixXf &in, &out, &one, &two; const Eigen::VectorXf &inB, &outB, &oneB, &twoB, &g1, &g2; const Eigen::Tensor1dXf &n1, &n1B, &n2, &n2B, &n3, &n3B, &no, &noB; bool self; };

            T attend (const Attends& a, T q, T k)
            {
                const int64_t c = q->ne[0], heads = 8, each = c / heads;
                T qn = layerNorm (q, vec (a.n1), vec (a.n1B)), kn = a.self ? qn : layerNorm (k, vec (a.n2), vec (a.n2B));
                const auto asks = [&] (T of, int which)
                {
                    const Eigen::MatrixXf w = a.in.block (which * c, 0, c, c);
                    const Eigen::VectorXf b = a.inB.segment (which * c, c);
                    T y = one (of, matrix (w), vec (b));
                    return ggml_reshape_3d (ctx, y, each, heads, of->ne[1]);
                };
                T Q = ggml_cont (ctx, ggml_permute (ctx, asks (qn, 0), 0, 2, 1, 3)), K = ggml_cont (ctx, ggml_permute (ctx, asks (kn, 1), 0, 2, 1, 3));          // [each, tokens, heads]
                T V = ggml_cont (ctx, ggml_permute (ctx, asks (kn, 2), 1, 2, 0, 3));                                                                         // [tokens, each, heads]
                T score = ggml_soft_max (ctx, ggml_scale (ctx, ggml_mul_mat (ctx, K, Q), 1.0f / std::sqrt ((float) each)));                                  // [keys, asks, heads]
                T y = ggml_cont (ctx, ggml_permute (ctx, ggml_mul_mat (ctx, V, score), 0, 2, 1, 3));                                                         // [each, heads, asks]
                y = one (ggml_reshape_2d (ctx, y, c, q->ne[1]), matrix (a.out), vec (a.outB));
                q = add (q, mul (y, vec (a.g1)));
                T h = gelu (one (layerNorm (q, vec (a.n3), vec (a.n3B)), matrix (a.one), vec (a.oneB)));
                q = add (q, mul (one (h, matrix (a.two), vec (a.twoB)), vec (a.g2)));
                return groupNorm (q, vec (a.no), vec (a.noB));
            }
            T alone (const demucs_model& m, T q, int f, int i)
            {
                const auto& c = *m.crosstransformer;
                return attend ({ c.crosstransformer_my_layers_self_attn_in_proj_weight[f][i], c.crosstransformer_my_layers_self_attn_out_proj_weight[f][i], c.crosstransformer_my_layers_linear1_weight[f][i], c.crosstransformer_my_layers_linear2_weight[f][i],
                                 c.crosstransformer_my_layers_self_attn_in_proj_bias[f][i], c.crosstransformer_my_layers_self_attn_out_proj_bias[f][i], c.crosstransformer_my_layers_linear1_bias[f][i], c.crosstransformer_my_layers_linear2_bias[f][i],
                                 c.crosstransformer_my_layers_gamma_1_scale[f][i], c.crosstransformer_my_layers_gamma_2_scale[f][i],
                                 c.crosstransformer_my_layers_norm1_weight[f][i], c.crosstransformer_my_layers_norm1_bias[f][i], c.crosstransformer_my_layers_norm1_weight[f][i], c.crosstransformer_my_layers_norm1_bias[f][i],
                                 c.crosstransformer_my_layers_norm2_weight[f][i], c.crosstransformer_my_layers_norm2_bias[f][i], c.crosstransformer_my_layers_norm_out_weight[f][i], c.crosstransformer_my_layers_norm_out_bias[f][i], true }, q, q);
            }
            T across (const demucs_model& m, T q, T k, int f, int i)
            {
                const auto& c = *m.crosstransformer;
                return attend ({ c.crosstransformer_cross_layers_cross_attn_in_proj_weight[f][i], c.crosstransformer_cross_layers_cross_attn_out_proj_weight[f][i], c.crosstransformer_cross_layers_linear1_weight[f][i], c.crosstransformer_cross_layers_linear2_weight[f][i],
                                 c.crosstransformer_cross_layers_cross_attn_in_proj_bias[f][i], c.crosstransformer_cross_layers_cross_attn_out_proj_bias[f][i], c.crosstransformer_cross_layers_linear1_bias[f][i], c.crosstransformer_cross_layers_linear2_bias[f][i],
                                 c.crosstransformer_cross_layers_gamma_1_scale[f][i], c.crosstransformer_cross_layers_gamma_2_scale[f][i],
                                 c.crosstransformer_cross_layers_norm1_weight[f][i], c.crosstransformer_cross_layers_norm1_bias[f][i], c.crosstransformer_cross_layers_norm2_weight[f][i], c.crosstransformer_cross_layers_norm2_bias[f][i],
                                 c.crosstransformer_cross_layers_norm3_weight[f][i], c.crosstransformer_cross_layers_norm3_bias[f][i], c.crosstransformer_cross_layers_norm_out_weight[f][i], c.crosstransformer_cross_layers_norm_out_bias[f][i], false }, q, k);
            }
            /** Where each token lies: of the spectrum in time and in pitch, of the time branch in time. */
            T places2 (int c, int pitch, int time)
            {
                return keep (c, pitch * time, [=] (float* v)
                {
                    const int d = c / 2;
                    for (int t = 0; t < time; ++t) for (int p = 0; p < pitch; ++p) for (int j = 0; j < d / 2; ++j)
                    {
                        const float div = std::exp ((float) (2 * j) * (-std::log (10000.0f) / (float) d));
                        float* at = v + c * (p + pitch * t);
                        at[2 * j] = std::sin ((float) t * div); at[2 * j + 1] = std::cos ((float) t * div);
                        at[d + 2 * j] = std::sin ((float) p * div); at[d + 2 * j + 1] = std::cos ((float) p * div);
                    }
                });
            }
            T places1 (int c, int time)
            {
                return keep (c, time, [=] (float* v)
                {
                    const int d = c / 2;
                    for (int t = 0; t < time; ++t) for (int i = 0; i < d; ++i)
                    {
                        const float phase = (float) t / std::pow (10000.0f, (float) i / (float) (d - 1));
                        v[i + c * t] = std::cos (phase); v[i + d + c * t] = std::sin (phase);
                    }
                });
            }

            //==============================================================================
            bool build (const demucs_model& m, On on, int threads, std::string& why, std::shared_ptr<Weights> known)
            {
                if (on == On::graphics)
                {
                    auto* g = ggml_backend_init_by_type (GGML_BACKEND_DEVICE_TYPE_GPU, nullptr);
                    if (g == nullptr) g = ggml_backend_init_by_type (GGML_BACKEND_DEVICE_TYPE_IGPU, nullptr);
                    if (g == nullptr) { why = "no graphics processor"; return false; }
                    backends.push_back (g);
                    name = ggml_backend_dev_description (ggml_backend_get_device (g));
                }
                else if (auto* a = ggml_backend_init_by_type (GGML_BACKEND_DEVICE_TYPE_ACCEL, nullptr)) backends.push_back (a);           // (Accelerate, where it is)
                auto* cpu = ggml_backend_cpu_init();
                if (cpu == nullptr) { why = "no processor"; return false; }
                ggml_backend_cpu_set_n_threads (cpu, threads);
                ggml_backend_cpu_set_abort_callback (cpu, [] (void* self) { const auto* s = static_cast<Net*> (self)->stop; return s != nullptr && s->load(); }, this);
                if (on == On::processors) name = backends.empty() ? "processors" : "processors with " + std::string (ggml_backend_name (backends[0]));
                backends.push_back (cpu);

                constexpr size_t most = 4096;
                weights = known;
                if (weights == nullptr)
                {
                    weights = std::make_shared<Weights>();
                    weights->store = ggml_init ({ most * ggml_tensor_overhead(), nullptr, true });
                }
                ctx = ggml_init ({ 2 * most * ggml_tensor_overhead() + ggml_graph_overhead_custom (most, false), nullptr, true });
                if (weights->store == nullptr || ctx == nullptr) { why = "no memory"; return false; }

                using namespace demucscpp;
                x = ggml_new_tensor_3d (ctx, GGML_TYPE_F32, 4, 2048, FREQ_BRANCH_LEN);
                xt = ggml_new_tensor_3d (ctx, GGML_TYPE_F32, 2, TIME_BRANCH_LEN_IN, 1);
                ggml_set_input (x); ggml_set_input (xt);

                T f = freqDown (m, x, 0), t = timeDown (m, xt, 0);
                {
                    const auto& e = m.freq_emb_embedding_weight;                               // (pitch, channel)
                    f = add (f, keep (e.cols(), e.rows(), [&e] (float* v) { for (long p = 0; p < e.rows(); ++p) for (long c = 0; c < e.cols(); ++c) v[c + e.cols() * p] = 2.0f * e (p, c); }));
                }
                T skipF[4] = { f }, skipT[4] = { t };
                for (int l = 1; l < 4; ++l) { skipF[l] = f = freqDown (m, f, l); skipT[l] = t = timeDown (m, t, l); }

                const auto pitch = (int) f->ne[1], frames = (int) f->ne[2];
                f = ggml_reshape_2d (ctx, f, f->ne[0], (int64_t) pitch * frames);
                if (m.is_4sources)
                {
                    const auto& c = static_cast<const demucs_crosstransformer_4s&> (*m.crosstransformer);
                    f = one (f, conv (c.channel_upsampler_weight), vec (c.channel_upsampler_bias));
                    t = one (t, conv (c.channel_upsampler_t_weight), vec (c.channel_upsampler_t_bias));
                }
                {
                    const auto& c = *m.crosstransformer;
                    const int wide = (int) f->ne[0];
                    f = add (layerNorm (f, vec (c.crosstransformer_norm_in_weight), vec (c.crosstransformer_norm_in_bias)), places2 (wide, pitch, frames));
                    t = add (layerNorm (t, vec (c.crosstransformer_norm_in_t_weight), vec (c.crosstransformer_norm_in_t_bias)), places1 (wide, (int) t->ne[1]));
                    for (int i = 0; i < 3; ++i)
                    {
                        f = alone (m, f, 0, i); t = alone (m, t, 1, i);
                        if (i == 2) break;
                        T was = f;
                        f = across (m, f, t, 0, i); t = across (m, t, was, 1, i);
                    }
                }
                if (m.is_4sources)
                {
                    const auto& c = static_cast<const demucs_crosstransformer_4s&> (*m.crosstransformer);
                    f = one (f, conv (c.channel_downsampler_weight), vec (c.channel_downsampler_bias));
                    t = one (t, conv (c.channel_downsampler_t_weight), vec (c.channel_downsampler_t_bias));
                }
                f = ggml_reshape_3d (ctx, f, f->ne[0], pitch, frames);
                const int64_t lengths[] { TIME_BRANCH_LEN_2, TIME_BRANCH_LEN_1, TIME_BRANCH_LEN_0, TIME_BRANCH_LEN_IN };
                for (int l = 0; l < 4; ++l) { f = freqUp (m, f, skipF[3 - l], l); t = timeUp (m, t, skipT[3 - l], l, lengths[l]); }
                outX = solid (f); outT = solid (t);
                ggml_set_output (outX); ggml_set_output (outT);

                graph = ggml_new_graph_custom (ctx, most, false);
                ggml_build_forward_expand (graph, outX);
                ggml_build_forward_expand (graph, outT);

                if (weights->held == nullptr)
                {
                    weights->held = ggml_backend_alloc_ctx_tensors (weights->store, on == On::graphics ? backends[0] : cpu);
                    if (weights->held == nullptr) { why = "no memory for the weights"; return false; }
                    ggml_backend_buffer_set_usage (weights->held, GGML_BACKEND_BUFFER_USAGE_WEIGHTS);
                    for (auto& [tensor, v] : filled) ggml_backend_tensor_set (tensor, v.data(), 0, v.size() * sizeof (float));
                    filled.clear(); filled.shrink_to_fit();
                }
                if (on == On::graphics)
                    for (int i = 0; i < ggml_graph_n_nodes (graph); ++i)
                        if (auto* n = ggml_graph_node (graph, i); ! ggml_backend_supports_op (backends[0], n)) { why = std::string ("it has no ") + ggml_op_desc (n); return false; }
                sched = ggml_backend_sched_new (backends.data(), nullptr, (int) backends.size(), most, false, false);
                if (sched == nullptr || ! ggml_backend_sched_alloc_graph (sched, graph)) { why = "no memory for the work"; return false; }
                for (auto b : backends) bytes += ggml_backend_sched_get_buffer_size (sched, b);
                return true;
            }

            bool run (demucscpp::demucs_segment_buffers& b, const std::atomic<bool>* s) override
            {
                if (b.x.dimension (2) != x->ne[2] || b.xt.dimension (2) != xt->ne[1]) return false;
                const std::lock_guard<std::mutex> l (turn);
                if (s != nullptr && s->load()) return false;
                stop = s;
                ggml_backend_tensor_set (x, b.x.data(), 0, ggml_nbytes (x));
                ggml_backend_tensor_set (xt, b.xt.data(), 0, ggml_nbytes (xt));
                const bool ok = ggml_backend_sched_graph_compute (sched, graph) == GGML_STATUS_SUCCESS && (s == nullptr || ! s->load());
                stop = nullptr;
                if (! ok) return false;
                ggml_backend_tensor_get (outX, b.x_out.data(), 0, ggml_nbytes (outX));
                ggml_backend_tensor_get (outT, b.xt_out.data(), 0, ggml_nbytes (outT));
                // (what is not a number would go into every stem)
                float sum = 0;
                for (const auto* o : { &b.x_out, &b.xt_out }) for (long i = 0; i < o->size(); ++i) sum += std::abs (o->data()[i]) > 1.0e6f || ! (o->data()[i] == o->data()[i]) ? 1.0f : 0.0f;
                return sum == 0.0f;
            }
        };
    }

    std::string StemNet::graphicsHere()
    {
        for (auto type : { GGML_BACKEND_DEVICE_TYPE_GPU, GGML_BACKEND_DEVICE_TYPE_IGPU })
            if (auto* d = ggml_backend_dev_by_type (type)) return ggml_backend_dev_description (d);
        return {};
    }

    std::shared_ptr<StemNet> StemNet::make (const demucscpp::demucs_model& m, On on, std::string& why, int threads, const StemNet* sharing)
    {
        // (what ggml says while it goes is not for the log; what goes wrong is)
        static const bool quiet = [] { ggml_log_set ([] (ggml_log_level l, const char* s, void*) { if (l == GGML_LOG_LEVEL_ERROR) std::fputs (s, stderr); }, nullptr); return true; }();
        (void) quiet;
        auto n = std::make_shared<Net>();
        const auto* other = on == On::processors ? dynamic_cast<const Net*> (sharing) : nullptr;
        return n->build (m, on, threads, why, other != nullptr ? other->weights : nullptr) ? n : nullptr;
    }
}
