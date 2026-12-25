#pragma once

#include "stems/Separator.h"
#include "net/Fetch.h"

/*  Fetching the Demucs weights, once, on request (Separate Stems asks first; nothing is fetched otherwise).

    Each file comes from demucs.cpp's own copy on Hugging Face, or, if that cannot be reached, from this project's
    "models-v1" release (made by the Models workflow from Meta's original checkpoints, converted without PyTorch).
    Either way the file is kept only if its SHA-256 is the one written in Separator.cpp: a wrong, partial or
    tampered file is thrown away. The fetching itself is net::fetch: files come in under a ".part" name, an interrupted
    fetch goes on from its last byte the next time, and with Unplugged on nothing is fetched. */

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

    /** One file from one address: through the gate, gone on with after an interruption, checked. Empty if it is good, else what was wrong. */
    inline juce::String fetchOne (const ModelFile& m, const juce::String& url, const juce::File& to,
                                  const std::function<bool (juce::int64)>& onBytes)
    {
        net::Wanted w;
        w.what = net::What::stemModel;
        w.addresses = { url };
        w.to = to;
        w.bytes = m.bytes;
        w.sha256 = m.sha256;
        const auto r = net::fetch (w, [&] (const net::Progress& p) { return onBytes (p.checking ? m.bytes : p.done); });
        return r.startsWith (juce::URL (url).getDomain() + ": ") ? r.fromFirstOccurrenceOf (": ", false, false) : r;       // the caller names the source itself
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
