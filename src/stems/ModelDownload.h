#pragma once

#include "stems/Separator.h"

/*  Fetching the Demucs weights, once, on request (Separate Stems asks first; nothing is fetched otherwise).

    Each file comes from demucs.cpp's own copy on Hugging Face, or, if that cannot be reached, from this project's
    "models-v1" release (made by the Models workflow from Meta's original checkpoints, converted without PyTorch).
    Either way the file is kept only if its SHA-256 is the one written in Separator.cpp: a wrong, partial or
    tampered file is thrown away. Files go to a ".part" name while they come in, so an interrupted fetch never
    leaves a file that looks whole. */

namespace tonkori::stems
{
    inline juce::StringArray sourcesFor (const ModelFile& m)
    {
        // this project's own release first (made from Meta's checkpoints by .github/workflows/models.yml, hashes
        // checked there); Hugging Face's copy answered 401 to the build Mac on 10 Dec 2026, so it is the second source
        return { "https://github.com/maamo-maker/tonkori-daw/releases/download/models-v1/" + juce::String (m.file),
                 "https://huggingface.co/Retrobear/demucs.cpp/resolve/main/" + juce::String (m.file) };
    }

    inline juce::String sha256Of (const juce::File& f) { return juce::SHA256 (f).toHexString(); }

    /** The files a quality needs that are missing or not the right size. */
    inline std::vector<ModelFile> missingFor (Quality q, const juce::File& folder = modelFolder())
    {
        std::vector<ModelFile> out;
        for (auto& m : filesFor (q))
            if (folder.getChildFile (m.file).getSize() != m.bytes) out.push_back (m);
        return out;
    }

    inline juce::int64 bytesToFetch (Quality q, const juce::File& folder = modelFolder())
    {
        juce::int64 n = 0;
        for (auto& m : missingFor (q, folder)) n += m.bytes;
        return n;
    }

    /** Copies one stream into `to`, checking it against the file's hash. Empty if it is good, else what was wrong. */
    inline juce::String fetchOne (const ModelFile& m, const juce::String& url, const juce::File& to,
                                  const std::function<bool (juce::int64)>& onBytes)
    {
        int status = 0;
        auto in = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                        .withConnectionTimeoutMs (20000)
                                                        .withNumRedirectsToFollow (8)
                                                        .withStatusCode (&status));
        if (in == nullptr || status >= 400) return "could not reach " + juce::URL (url).getDomain() + (status >= 400 ? " (" + juce::String (status) + ")" : juce::String());
        auto part = to.withFileExtension (".part");
        part.deleteFile();
        {
            juce::FileOutputStream out (part);
            if (! out.openedOk()) return "could not write " + part.getFullPathName();
            // 64 KB a read: a read waits until its bytes arrive, and a Cancel is heard only between reads
            constexpr int chunk = 1 << 16;
            juce::HeapBlock<char> buf (chunk);
            juce::int64 got = 0;
            for (;;)
            {
                const int n = in->read (buf.getData(), chunk);
                if (n <= 0) break;
                if (! out.write (buf.getData(), (size_t) n)) { out.flush(); part.deleteFile(); return "the disk is full"; }
                got += n;
                if (! onBytes (got)) { out.flush(); part.deleteFile(); return "cancelled"; }
            }
            out.flush();
        }
        if (part.getSize() != m.bytes) { const auto sz = part.getSize(); part.deleteFile(); return "incomplete (" + juce::String (sz) + " of " + juce::String (m.bytes) + " bytes)"; }
        if (sha256Of (part) != m.sha256) { part.deleteFile(); return "its SHA-256 is not the expected one (thrown away)"; }
        to.deleteFile();
        return part.moveFileTo (to) ? juce::String() : "could not move it into place";
    }

    /** Fetches what a quality is missing. `progress` gets 0..1 and a line of text, and returns false to cancel.
        Returns an empty string, "cancelled", or what went wrong (per file, per source). */
    inline juce::String fetchModels (Quality q, const juce::File& folder, std::function<bool (double, const juce::String&)> progress)
    {
        folder.createDirectory();
        const auto missing = missingFor (q, folder);
        juce::int64 total = 0, before = 0;
        for (auto& m : missing) total += m.bytes;
        juce::StringArray problems;
        for (auto& m : missing)
        {
            juce::StringArray tried;
            bool ok = false;
            for (auto& src : sourcesFor (m))
            {
                const auto r = fetchOne (m, src, folder.getChildFile (m.file), [&] (juce::int64 got)
                {
                    return ! progress || progress ((double) (before + got) / (double) std::max<juce::int64> (1, total),
                                                   juce::String (m.file) + "  from " + juce::URL (src).getDomain());
                });
                if (r == "cancelled") return r;
                if (r.isEmpty()) { ok = true; break; }
                tried.add (juce::URL (src).getDomain() + ": " + r);
            }
            if (! ok) problems.add (juce::String (m.file) + " - " + tried.joinIntoString ("; "));
            before += m.bytes;
        }
        return problems.joinIntoString ("\n");
    }
}
