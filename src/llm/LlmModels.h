#pragma once

#include <JuceHeader.h>
#include "TonkoriLlmData.h"
#include "../net/Sha256.h"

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

    using tonkori::Sha256;
}
