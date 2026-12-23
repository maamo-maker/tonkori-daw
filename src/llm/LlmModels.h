#pragma once

#include <JuceHeader.h>
#include "TonkoriLlmData.h"
#if JUCE_MAC
 #include <CommonCrypto/CommonDigest.h>
#endif

/*  Tonkori LLM (docs/PLAN-TONKORI-LLM.md): the models that may answer, as listed in the app (resources/llm/models.json).

    A model is known by its SHA-256: whoever served the file, it is the expected one only when that matches. The names
    shown are Tonkori's ("Tonkori LLM, Quick"); the weights behind each, their maker and licence are named under
    Help > Licences. */

namespace tonkori::llm
{
    enum class Role { quick, deep, search, ci };

    struct Model
    {
        juce::String id;                                     // "quick", "quick-2", "deep"
        Role role = Role::quick;
        juce::String name;                                   // what is shown
        juce::String file;                                   // the file's name
        juce::int64 bytes = 0;
        juce::String sha256;                                 // lower-case hex
        juce::String link;                                   // the file itself
        juce::String weights, maker, page, licence;          // for Help > Licences and the licences folder
        juce::int64 workingBytes = 0;                        // beside the weights, at its full context
        int context = 16384;
        juce::String thinking { "off" };                     // off, or low: it thinks a little before it answers
    };

    /** "6.6 GB", as drives and the Finder count. */
    inline juce::String gigabytes (juce::int64 bytes, int places = 1)
    {
        const double g = (double) bytes / 1.0e9;
        return (places > 0 ? juce::String (g, places) : juce::String (juce::roundToInt (g))) + " GB";
    }

    /** The models in a list, or none with `error` saying why. One bad row refuses the list: it is Tonkori's own. */
    inline std::vector<Model> parseModels (const juce::String& json, juce::String& error)
    {
        error = {};
        juce::var v;
        if (juce::JSON::parse (json, v).failed() || ! v["models"].isArray()) { error = "The list of models could not be read."; return {}; }
        std::vector<Model> out;
        for (auto& r : *v["models"].getArray())
        {
            Model m;
            auto s = [&r] (const char* k) { return r[k].toString().trim(); };
            m.id = s ("id"); m.name = s ("name"); m.file = s ("file"); m.sha256 = s ("sha256").toLowerCase(); m.link = s ("link");
            m.weights = s ("weights"); m.maker = s ("maker"); m.page = s ("page"); m.licence = s ("licence");
            m.bytes = (juce::int64) r["bytes"];
            m.workingBytes = (juce::int64) r["workingBytes"];
            m.context = (int) r.getProperty ("context", 16384);
            m.thinking = s ("thinking") == "low" ? "low" : "off";
            const auto role = s ("role");
            m.role = role == "deep" ? Role::deep : role == "search" ? Role::search : role == "ci" ? Role::ci : Role::quick;
            const bool plainFile = m.file.isNotEmpty() && ! m.file.containsAnyOf ("/\\") && ! m.file.startsWithChar ('.');
            if (m.id.isEmpty() || m.name.isEmpty() || ! plainFile || m.bytes <= 0 || m.sha256.length() != 64 || ! m.sha256.containsOnly ("0123456789abcdef"))
            {
                error = "The list of models has a row that is not whole (" + (m.id.isNotEmpty() ? m.id : juce::String ("no name")) + ").";
                return {};
            }
            out.push_back (m);
        }
        return out;
    }

    /** The app's own list. */
    inline const std::vector<Model>& models()
    {
        static const std::vector<Model> all = []
        {
            juce::String error;
            auto list = parseModels (juce::String::fromUTF8 (TonkoriLlmData::models_json, TonkoriLlmData::models_jsonSize), error);
            jassert (error.isEmpty());
            return list;
        }();
        return all;
    }
    inline const Model* findModel (const juce::String& id, const std::vector<Model>& in = models())
    {
        for (auto& m : in) if (m.id == id) return &m;
        return nullptr;
    }

    //==============================================================================
    /** SHA-256 in pieces, so a file is checked while it is read or copied. On the Mac the system's own (its processor has
        instructions for it: a 16 GB file must not cost a minute); elsewhere this one (FIPS 180-4). */
    class Sha256
    {
        static constexpr int unspaced = 0;                       // the letters in one piece, not in groups
    public:
       #if JUCE_MAC
        Sha256() { CC_SHA256_Init (&ctx); }
        void add (const void* data, size_t n)
        {
            auto* p = static_cast<const char*> (data);
            for (; n > 0;) { const auto k = (CC_LONG) std::min (n, (size_t) 1 << 30); CC_SHA256_Update (&ctx, p, k); p += k; n -= k; }
        }
        juce::String finish()
        {
            unsigned char d[CC_SHA256_DIGEST_LENGTH];
            CC_SHA256_Final (d, &ctx);
            return juce::String::toHexString (d, (int) sizeof (d), unspaced);
        }
    private:
        CC_SHA256_CTX ctx;
       #else
        void add (const void* data, size_t n)
        {
            auto* p = static_cast<const juce::uint8*> (data);
            total += n;
            while (n > 0)
            {
                if (held == 0 && n >= 64) { block (p); p += 64; n -= 64; continue; }
                const auto k = std::min (n, (size_t) 64 - held);
                std::memcpy (part + held, p, k);
                held += k; p += k; n -= k;
                if (held == 64) { block (part); held = 0; }
            }
        }
        juce::String finish()
        {
            const juce::uint64 bits = total * 8;
            const juce::uint8 one = 0x80, zero = 0;
            add (&one, 1);
            while (held != 56) add (&zero, 1);
            juce::uint8 len[8];
            for (int i = 0; i < 8; ++i) len[i] = (juce::uint8) (bits >> (56 - 8 * i));
            add (len, 8);
            juce::uint8 d[32];
            for (int i = 0; i < 32; ++i) d[i] = (juce::uint8) (h[i / 4] >> (24 - 8 * (i % 4)));
            return juce::String::toHexString (d, 32, unspaced);
        }
    private:
        juce::uint32 h[8] { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
        juce::uint8 part[64] {};
        size_t held = 0;
        juce::uint64 total = 0;

        static juce::uint32 rot (juce::uint32 x, int n) { return (x >> n) | (x << (32 - n)); }
        void block (const juce::uint8* p)
        {
            static const juce::uint32 k[64] {
                0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
                0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
                0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
                0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
            juce::uint32 w[64];
            for (int i = 0; i < 16; ++i) w[i] = (juce::uint32) p[4 * i] << 24 | (juce::uint32) p[4 * i + 1] << 16 | (juce::uint32) p[4 * i + 2] << 8 | p[4 * i + 3];
            for (int i = 16; i < 64; ++i)
                w[i] = w[i - 16] + (rot (w[i - 15], 7) ^ rot (w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] + (rot (w[i - 2], 17) ^ rot (w[i - 2], 19) ^ (w[i - 2] >> 10));
            juce::uint32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; ++i)
            {
                const auto t1 = hh + (rot (e, 6) ^ rot (e, 11) ^ rot (e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
                const auto t2 = (rot (a, 2) ^ rot (a, 13) ^ rot (a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
                hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        }
       #endif
    };
}
