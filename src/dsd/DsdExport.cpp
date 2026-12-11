#include "DsdExport.h"
#include <deque>

namespace tonkori::dsd
{
juce::String ExportResult::describe() const
{
    const auto total = juce::jmax ((juce::int64) 1, nativeSamples + modulatedSamples);
    juce::String s;
    if (nativeSamples == 0) s = "all of it modulated from the DXD mix";
    else if (modulatedSamples == 0) s = "the original DSD bits throughout (nothing was changed)";
    else s = juce::String (100.0 * (double) nativeSamples / (double) total, 1) + " % the original DSD bits, the rest modulated from the DXD mix";
    if (limitedSamples > 0)
        s << "; peaks above -2.5 dBFS (75 % modulation) were held there";
    return s;
}

namespace
{
    struct OpenNative
    {
        NativeSource src;
        Reader dsd;
        std::unique_ptr<juce::AudioFormatReader> dxd;
        juce::int64 dxdLength = 0;
    };

    /** Bytes waiting to be written, per channel, with the DXD sample the first one belongs to. */
    struct ChannelQueue
    {
        std::deque<uint8_t> bytes;
    };
}

ExportResult exportFromDxd (const juce::File& dxdMix, const std::vector<NativeSource>& natives, const juce::File& dest,
                            const ExportOptions& options, std::function<bool (double)> progress)
{
    ExportResult result;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> mix (wav.createReaderFor (dxdMix.createInputStream().release(), true));
    if (mix == nullptr) { result.error = "The rendered mix could not be read."; return result; }
    if (std::abs (mix->sampleRate - 352800.0) > 0.5) { result.error = "The mix must be rendered at 352.8 kHz (DXD) for DSD."; return result; }

    const int numCh = (int) mix->numChannels;
    const int multiple = options.multiple == 2 || options.multiple == 4 ? options.multiple : 1;
    const double dsdRate = rateForMultiple (multiple);
    const int bytesPerDxd = multiple;                     // 8 x multiple DSD bits per DXD sample
    result.channels = numCh;

    // the clips whose own DSD can be used: same rate, same channel count, both files readable
    std::vector<std::unique_ptr<OpenNative>> open;
    for (auto& n : natives)
    {
        auto o = std::make_unique<OpenNative>();
        o->src = n;
        juce::String err;
        if (! o->dsd.open (n.dsd, err)) continue;
        if (std::abs (o->dsd.getInfo().sampleRate - dsdRate) > 1.0 || o->dsd.getInfo().numChannels != numCh) continue;
        o->dxd.reset (wav.createReaderFor (n.dxd.createInputStream().release(), true));
        if (o->dxd == nullptr || (int) o->dxd->numChannels != numCh || std::abs (o->dxd->sampleRate - 352800.0) > 0.5) continue;
        o->dxdLength = o->dxd->lengthInSamples;
        open.push_back (std::move (o));
    }

    Writer writer;
    if (! writer.open (dest, options.container, numCh, dsdRate, result.error)) return result;

    std::vector<std::unique_ptr<PcmToDsd>> enc;
    for (int c = 0; c < numCh; ++c) enc.push_back (std::make_unique<PcmToDsd> (352800.0, dsdRate));
    if (! enc[0]->isValid()) { result.error = "Cannot modulate to " + multipleName (multiple) + "."; writer.close(); dest.deleteFile(); return result; }

    constexpr int block = 2048;
    const juce::int64 total = mix->lengthInSamples;
    juce::AudioBuffer<float> mixBuf (numCh, block), clipBuf (numCh, block);
    std::vector<ChannelQueue> modulated ((size_t) numCh);
    std::vector<std::vector<uint8_t>> encoded ((size_t) numCh), nativeBytes;

    // a decision for each block: -1 modulated, else the native source's index and where in its DSD the block starts
    struct Decision { juce::int64 length; int native; uint64_t dsdByte; };
    std::deque<Decision> pending;
    std::vector<const uint8_t*> ptrs ((size_t) numCh);
    std::vector<std::vector<uint8_t>> outBytes ((size_t) numCh);
    uint64_t lastNativeEndBits = 0;   // a native last block that reaches the end of its source: the source's exact length
    bool lastWasNativeEnd = false;

    auto writeReady = [&] (bool final) -> bool
    {
        while (! pending.empty())
        {
            const auto d = pending.front();
            const auto need = (size_t) (d.length * bytesPerDxd);
            if (modulated[0].bytes.size() < need && ! final) return true;          // the modulator's output has not caught up yet
            const auto have = std::min (need, modulated[0].bytes.size());
            for (int c = 0; c < numCh; ++c)
            {
                auto& q = modulated[(size_t) c].bytes;
                auto& o = outBytes[(size_t) c];
                o.assign (q.begin(), q.begin() + (std::ptrdiff_t) have);
                q.erase (q.begin(), q.begin() + (std::ptrdiff_t) have);
                o.resize (need, silenceByte);
            }
            if (d.native >= 0)
            {
                auto& r = open[(size_t) d.native]->dsd;
                std::vector<std::vector<uint8_t>> got;
                const uint64_t left = r.bytesPerChannel() - std::min (r.bytesPerChannel(), d.dsdByte);
                const int want = (int) std::min<uint64_t> (need, left);
                if (! r.seekToByte (d.dsdByte) || r.read (got, want) != want) { result.error = "The original DSD could not be read."; return false; }
                for (int c = 0; c < numCh; ++c)
                {
                    outBytes[(size_t) c] = std::move (got[(size_t) c]);
                    outBytes[(size_t) c].resize (need, silenceByte);     // a source that ends inside its last DXD sample
                }
                result.nativeSamples += d.length;
                lastWasNativeEnd = d.dsdByte + need >= r.bytesPerChannel();
                lastNativeEndBits = r.getInfo().samplesPerChannel - std::min<uint64_t> (r.getInfo().samplesPerChannel, d.dsdByte * 8);
            }
            else
            {
                result.modulatedSamples += d.length;
                lastWasNativeEnd = false;
            }
            for (int c = 0; c < numCh; ++c) ptrs[(size_t) c] = outBytes[(size_t) c].data();
            if (! writer.write (ptrs.data(), (int) need)) { result.error = "Writing " + dest.getFileName() + " failed (is the disk full?)"; return false; }
            pending.pop_front();
        }
        return true;
    };

    for (juce::int64 pos = 0; pos < total; pos += block)
    {
        const int n = (int) std::min<juce::int64> (block, total - pos);
        mixBuf.setSize (numCh, n, false, false, true);
        mix->read (&mixBuf, 0, n, pos, true, true);

        // the modulator always runs, so it is settled wherever it takes over
        for (int c = 0; c < numCh; ++c)
        {
            encoded[(size_t) c].clear();
            enc[(size_t) c]->push (mixBuf.getReadPointer (c), n, encoded[(size_t) c]);
            auto& q = modulated[(size_t) c].bytes;
            q.insert (q.end(), encoded[(size_t) c].begin(), encoded[(size_t) c].end());
        }

        // is this block exactly an untouched DSD clip?
        Decision d { n, -1, 0 };
        for (int i = 0; i < (int) open.size() && d.native < 0; ++i)
        {
            auto& o = *open[(size_t) i];
            const auto from = o.src.dxdStart + (pos - o.src.mixStart);
            if (pos < o.src.mixStart || pos + n > o.src.mixStart + o.src.length || from < 0 || from + n > o.dxdLength) continue;
            clipBuf.setSize (numCh, n, false, false, true);
            o.dxd->read (&clipBuf, 0, n, from, true, true);
            bool same = true;
            for (int c = 0; c < numCh && same; ++c)
                same = std::memcmp (clipBuf.getReadPointer (c), mixBuf.getReadPointer (c), sizeof (float) * (size_t) n) == 0;
            if (same) d = { n, i, (uint64_t) from * (uint64_t) bytesPerDxd };
        }
        pending.push_back (d);
        if (! writeReady (false)) { writer.close(); dest.deleteFile(); return result; }

        if (progress && ! progress ((double) (pos + n) / (double) juce::jmax ((juce::int64) 1, total)))
        {
            writer.close();
            dest.deleteFile();
            result.error = "Cancelled";
            return result;
        }
    }

    for (int c = 0; c < numCh; ++c)
    {
        encoded[(size_t) c].clear();
        enc[(size_t) c]->finish (encoded[(size_t) c]);
        auto& q = modulated[(size_t) c].bytes;
        q.insert (q.end(), encoded[(size_t) c].begin(), encoded[(size_t) c].end());
    }
    if (! writeReady (true)) { writer.close(); dest.deleteFile(); return result; }

    for (auto& e : enc) result.limitedSamples += e->modulator().limitedSamples();
    // a stream that ends on an untouched DSD clip's own end keeps that file's exact length in bits
    const uint64_t bytes = writer.bytesWrittenPerChannel();
    uint64_t exact = 0;
    if (lastWasNativeEnd && result.nativeSamples > 0)
    {
        const uint64_t lastBlockBytes = (uint64_t) ((total - 1) % block + 1) * (uint64_t) bytesPerDxd;
        exact = (bytes - lastBlockBytes) * 8 + lastNativeEndBits;
    }
    result.bitsPerChannel = exact > 0 ? exact : bytes * 8;
    if (! writer.close (exact)) { result.error = "Writing " + dest.getFileName() + " failed."; dest.deleteFile(); return result; }
    result.ok = true;
    return result;
}
}
