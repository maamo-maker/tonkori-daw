#pragma once
#include <atomic>
#include <memory>
#include <string>

namespace demucscpp { struct demucs_model; struct demucs_segment_buffers; }

/*  The network of the stems as one graph of matrix products, for ggml (MIT): on the Mac's graphics processor, or on its processors.
    It computes what demucs.cpp does between the spectrum and the masks, from the same weights, with the channels first in memory: a
    convolution is then a product with the neighbours laid beside each other, and nothing is copied out and in for it. */
namespace tonkori::stems
{
    class StemNet
    {
    public:
        enum class On { graphics, processors };

        /** The graph of this model with its weights where it will run. Nothing, and why, when it cannot run there. `sharing`: one that was made
            of the same model for the processors; its weights are used again. */
        static std::shared_ptr<StemNet> make (const demucscpp::demucs_model&, On, std::string& why, int threads = 1, const StemNet* sharing = nullptr);
        /** The name of this machine's graphics processor, if there is one it could run on. */
        static std::string graphicsHere();
        virtual ~StemNet() = default;

        /** From x and xt to x_out and xt_out, of one stretch of 7.8 s. One at a time (it waits for its turn). False when it could not. */
        virtual bool run (demucscpp::demucs_segment_buffers&, const std::atomic<bool>* stop = nullptr) = 0;
        virtual std::string device() const = 0;
        /** What it holds beside the weights, in bytes. */
        virtual size_t working() const = 0;
    };
}
