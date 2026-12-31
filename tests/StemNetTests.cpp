#include "StemNetTests.h"
#include "stems/Separator.h"
#include "stems/StemNet.h"
#include <crosstransformer.hpp>
#include <model.hpp>
#include <cstdlib>
#include <random>
#include <thread>

namespace stemnet
{
    /** Every weight of a model, one after another. */
    template <typename F> void everyWeight (demucscpp::demucs_model& m, F&& f)
    {
        const auto t = [&] (auto& x) { f (x.data(), (size_t) x.size()); };
        for (int i = 0; i < 4; ++i)
        {
            t (m.encoder_conv_weight[i]); t (m.encoder_conv_bias[i]); t (m.encoder_rewrite_weight[i]); t (m.encoder_rewrite_bias[i]);
            t (m.tencoder_conv_weight[i]); t (m.tencoder_conv_bias[i]); t (m.tencoder_rewrite_weight[i]); t (m.tencoder_rewrite_bias[i]);
            t (m.decoder_conv_tr_weight[i]); t (m.decoder_conv_tr_bias[i]); t (m.decoder_rewrite_weight[i]); t (m.decoder_rewrite_bias[i]);
            t (m.tdecoder_conv_tr_weight[i]); t (m.tdecoder_conv_tr_bias[i]); t (m.tdecoder_rewrite_weight[i]); t (m.tdecoder_rewrite_bias[i]);
            for (int a = 0; a < 2; ++a) for (int b = 0; b < 2; ++b) for (int k = 0; k < 2; ++k)
            {
                t (m.dconv_layers_0_conv1d_weight[a][b][i][k]); t (m.dconv_layers_0_conv1d_bias[a][b][i][k]);
                t (m.dconv_layers_1_groupnorm_weight[a][b][i][k]); t (m.dconv_layers_1_groupnorm_bias[a][b][i][k]);
                t (m.dconv_layers_3_conv1d_weight[a][b][i][k]); t (m.dconv_layers_3_conv1d_bias[a][b][i][k]);
                t (m.dconv_layers_4_groupnorm_weight[a][b][i][k]); t (m.dconv_layers_4_groupnorm_bias[a][b][i][k]);
                t (m.dconv_layers_6_scale[a][b][i][k]);
            }
        }
        t (m.freq_emb_embedding_weight);
        auto& c = *m.crosstransformer;
        t (c.crosstransformer_norm_in_weight); t (c.crosstransformer_norm_in_bias); t (c.crosstransformer_norm_in_t_weight); t (c.crosstransformer_norm_in_t_bias);
        for (int f_ = 0; f_ < 2; ++f_)
        {
            for (int i = 0; i < 3; ++i)
            {
                t (c.crosstransformer_my_layers_self_attn_in_proj_weight[f_][i]); t (c.crosstransformer_my_layers_self_attn_in_proj_bias[f_][i]); t (c.crosstransformer_my_layers_self_attn_out_proj_weight[f_][i]); t (c.crosstransformer_my_layers_self_attn_out_proj_bias[f_][i]);
                t (c.crosstransformer_my_layers_linear1_weight[f_][i]); t (c.crosstransformer_my_layers_linear1_bias[f_][i]); t (c.crosstransformer_my_layers_linear2_weight[f_][i]); t (c.crosstransformer_my_layers_linear2_bias[f_][i]);
                t (c.crosstransformer_my_layers_norm1_weight[f_][i]); t (c.crosstransformer_my_layers_norm1_bias[f_][i]); t (c.crosstransformer_my_layers_norm2_weight[f_][i]); t (c.crosstransformer_my_layers_norm2_bias[f_][i]);
                t (c.crosstransformer_my_layers_norm_out_weight[f_][i]); t (c.crosstransformer_my_layers_norm_out_bias[f_][i]); t (c.crosstransformer_my_layers_gamma_1_scale[f_][i]); t (c.crosstransformer_my_layers_gamma_2_scale[f_][i]);
            }
            for (int i = 0; i < 2; ++i)
            {
                t (c.crosstransformer_cross_layers_cross_attn_in_proj_weight[f_][i]); t (c.crosstransformer_cross_layers_cross_attn_in_proj_bias[f_][i]); t (c.crosstransformer_cross_layers_cross_attn_out_proj_weight[f_][i]); t (c.crosstransformer_cross_layers_cross_attn_out_proj_bias[f_][i]);
                t (c.crosstransformer_cross_layers_linear1_weight[f_][i]); t (c.crosstransformer_cross_layers_linear1_bias[f_][i]); t (c.crosstransformer_cross_layers_linear2_weight[f_][i]); t (c.crosstransformer_cross_layers_linear2_bias[f_][i]);
                t (c.crosstransformer_cross_layers_norm1_weight[f_][i]); t (c.crosstransformer_cross_layers_norm1_bias[f_][i]); t (c.crosstransformer_cross_layers_norm2_weight[f_][i]); t (c.crosstransformer_cross_layers_norm2_bias[f_][i]);
                t (c.crosstransformer_cross_layers_norm3_weight[f_][i]); t (c.crosstransformer_cross_layers_norm3_bias[f_][i]); t (c.crosstransformer_cross_layers_norm_out_weight[f_][i]); t (c.crosstransformer_cross_layers_norm_out_bias[f_][i]);
                t (c.crosstransformer_cross_layers_gamma_1_scale[f_][i]); t (c.crosstransformer_cross_layers_gamma_2_scale[f_][i]);
            }
        }
        if (m.is_4sources)
        {
            auto& s = static_cast<demucscpp::demucs_crosstransformer_4s&> (c);
            t (s.channel_upsampler_weight); t (s.channel_upsampler_bias); t (s.channel_downsampler_weight); t (s.channel_downsampler_bias);
            t (s.channel_upsampler_t_weight); t (s.channel_upsampler_t_bias); t (s.channel_downsampler_t_weight); t (s.channel_downsampler_t_bias);
        }
    }

    static std::unique_ptr<demucscpp::demucs_model> madeUp (bool four)
    {
        auto m = std::make_unique<demucscpp::demucs_model>();
        m->is_4sources = four;
        if (! four)
        {
            m->decoder_conv_tr_weight[3] = Eigen::Tensor4dXf (48, 24, 8, 1); m->decoder_conv_tr_bias[3] = Eigen::Tensor1dXf (24);
            m->tdecoder_conv_tr_weight[3] = Eigen::Tensor3dXf (48, 12, 8); m->tdecoder_conv_tr_bias[3] = Eigen::Tensor1dXf (12);
        }
        m->crosstransformer = demucscpp::initialize_crosstransformer (four);
        std::mt19937 r (7);
        everyWeight (*m, [&] (float* d, size_t n) { std::normal_distribution<float> g (0.0f, n > 2000 ? 0.05f : 0.4f); for (size_t i = 0; i < n; ++i) d[i] = g (r); });
        return m;
    }

    template <typename X> static double apart (const X& is, const X& other)
    {
        double d = 0, e = 0;
        for (Eigen::Index i = 0; i < is.size(); ++i) { const double q = (double) is.data()[i] - other.data()[i]; d += q * q; e += (double) is.data()[i] * is.data()[i]; }
        return 10.0 * std::log10 ((d + 1.0e-30) / (e + 1.0e-30));
    }

    void tests (const juce::File& dir, bool all, const std::function<void (bool, const juce::String&)>& check, const std::function<void (const juce::String&)>& say)
    {
        using namespace demucscpp;
        using tonkori::stems::StemNet;
        const auto now = [] { return juce::Time::getMillisecondCounterHiRes(); };
        const auto quiet = [] (float, const std::string&) {};
        constexpr int n = TIME_BRANCH_LEN_IN;
        for (bool four : { true, false })
        {
            if (! four && ! all) continue;
            const juce::String name = four ? "four stems" : "six stems";
            auto m = madeUp (four);
            demucs_segment_buffers a (2, n, four ? 4 : 6), b (2, n, four ? 4 : 6);
            stft_buffers s (a.padded_segment_samples);
            std::mt19937 r (3);
            std::normal_distribution<float> g (0.0f, 0.1f);
            for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) a.mix (c, i) = b.mix (c, i) = 0.3f * std::sin (0.02f * (float) (i * (1 + c))) + g (r);
            auto t = now();
            model_inference (*m, a, s, quiet, 0, 1);
            const double layers = now() - t;
            for (auto on : { StemNet::On::processors, StemNet::On::graphics })
            {
                std::string why;
                auto net = StemNet::make (*m, on, why);
                if (net == nullptr)
                {
                    if (on == StemNet::On::processors) check (false, "The network of " + name + " as one graph (" + juce::String (why) + ")");
                    else say ("the network of " + name + " on a graphics processor: " + juce::String (why));
                    continue;
                }
                double took = 0;
                int turns = 0;
                bool ran = true;
                m->heart = [&] (demucs_segment_buffers& x) { for (int k = 0; k < (on == StemNet::On::graphics ? 2 : 1); ++k) { const auto q = now(); ran = net->run (x) && ran; took = now() - q; ++turns; } return ran; };
                b.targets_out.setZero();
                model_inference (*m, b, s, quiet, 0, 1);
                m->heart = nullptr;
                const double off = apart (a.targets_out, b.targets_out);
                const auto figures = juce::String (off, 1) + " dB under the sound; " + juce::String (juce::roundToInt (layers)) + " ms by layers, " + juce::String (juce::roundToInt (took)) + " ms on " + juce::String (net->device()) + "; " + juce::String (juce::roundToInt (net->working() / 1.0e6)) + " MB";
                if (on == StemNet::On::processors)
                {
                    check (ran && turns == 1 && off < -100.0, "The network of " + name + " as one graph gives what its layers give (" + figures + ")");
                    // a second worker with the same weights, and a Cancel
                    auto second = StemNet::make (*m, on, why, 1, net.get());
                    net = nullptr;
                    demucs_segment_buffers c (2, n, four ? 4 : 6);
                    c.x = b.x; c.xt = b.xt;
                    const bool same = second != nullptr && second->run (c) && std::equal (c.x_out.data(), c.x_out.data() + c.x_out.size(), b.x_out.data()) && std::equal (c.xt_out.data(), c.xt_out.data() + c.xt_out.size(), b.xt_out.data());
                    check (same, "A second worker on the same weights gives the same, to the bit, also when the first is gone");
                    std::atomic<bool> stop { false };
                    std::thread ([&stop] { std::this_thread::sleep_for (std::chrono::milliseconds (300)); stop = true; }).detach();
                    const auto from = now();
                    const bool went = second != nullptr && second->run (c, &stop);
                    const double after = now() - from - 300.0;
                    while (! stop) std::this_thread::sleep_for (std::chrono::milliseconds (5));
                    check (! went && after < 1500.0, "Cancel is heard inside the network (" + juce::String (juce::roundToInt (after)) + " ms after it)");
                }
                else say ("the network of " + name + " on a graphics processor: " + figures);          // (a build Mac's is not a real one: the app tries each before it trusts it)
            }
        }

        // the real weights, where they are: a whole separation each way
        if (tonkori::stems::modelsPresent (tonkori::stems::Quality::fast))
        {
            juce::AudioBuffer<float> x (2, 44100 * 11);
            juce::Random r (9);
            for (int i = 0; i < x.getNumSamples(); ++i)
            {
                const double t = i / 44100.0, beat = std::fmod (t, 0.5), bass = 55.0 * std::pow (2.0, std::floor (t / 2.0) / 12.0);
                const float hit = (float) (std::exp (-40.0 * beat) * (0.5 * std::sin (6.2831853 * 60.0 * beat) + 0.25 * (r.nextFloat() - 0.5)));
                float line = 0;
                for (int h = 1; h < 6; ++h) line += (float) (0.12 / h * std::sin (6.2831853 * bass * h * t));
                const float voice = (float) (0.1 * std::sin (6.2831853 * 440.0 * t + 3.0 * std::sin (6.2831853 * 5.0 * t)) + 0.05 * std::sin (6.2831853 * 880.0 * t));
                x.setSample (0, i, hit + line + voice); x.setSample (1, i, hit + line - 0.3f * voice);
            }
            const auto one = [&] (const char* on)
            {
                if (on != nullptr) setenv ("TONKORI_STEMS_ON", on, 1); else unsetenv ("TONKORI_STEMS_ON");
                auto res = tonkori::stems::separate (x, 44100.0, tonkori::stems::Quality::fast, tonkori::stems::modelFolder());
                unsetenv ("TONKORI_STEMS_ON");
                return res;
            };
            const auto layers = one ("layers"), graph = one ("processors"), chosen = one (nullptr);
            const auto far = [&] (const tonkori::stems::Result& y)
            {
                double worst = -300;
                if (y.audio.size() != layers.audio.size() || y.audio.empty()) return 0.0;
                for (size_t k = 0; k < y.audio.size(); ++k)
                {
                    double d = 0, e = 0;
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < x.getNumSamples(); ++i) { const double q = (double) y.audio[k].getSample (c, i) - layers.audio[k].getSample (c, i); d += q * q; e += (double) x.getSample (c, i) * x.getSample (c, i); }
                    worst = juce::jmax (worst, 10.0 * std::log10 ((d + 1.0e-30) / (e + 1.0e-30)));
                }
                return worst;
            };
            check (graph.error.isEmpty() && far (graph) < -90.0, "The real model: every stem as one graph is what the layers give (" + juce::String (far (graph), 1) + " dB under the sound at most; " + juce::String (graph.seconds, 1) + " s, and " + juce::String (layers.seconds, 1) + " s by layers)");
            check (chosen.error.isEmpty() && far (chosen) < -60.0, "The real model where this Mac runs it best: the same stems (" + juce::String (far (chosen), 1) + " dB; " + juce::String (chosen.seconds, 1) + " s)");
            say ("tried here: " + tonkori::stems::modelFolder().getChildFile ("Graphics.txt").loadFileAsString().trim());
        }
        else say ("no stem models here: the real weights were not run");
        juce::ignoreUnused (dir);
    }
}
