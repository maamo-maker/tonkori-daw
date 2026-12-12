#include "FxCore.h"
#include <TonkoriPresets.h>

/*  Build 57: factory presets as data. Each built-in plug-in's presets are a file, resources/presets/<plug-in id>.json,
    compiled into the app (CMake: TonkoriPresets). The format, the categories and the naming guide are in
    docs/PRESETS.md; the self-test's group 115 checks every file. */

namespace tonkori::fx
{
    namespace
    {
        struct PresetFiles
        {
            std::map<juce::String, std::vector<Preset>> byId;
            juce::StringArray problems;
        };

        juce::StringArray toStrings (const juce::var& v)
        {
            juce::StringArray out;
            if (auto* a = v.getArray()) for (auto& x : *a) out.add (x.toString());
            return out;
        }

        void parseFile (const juce::String& fileName, const juce::String& text, PresetFiles& into)
        {
            const auto expected = fileName.upToLastOccurrenceOf (".json", false, true);
            juce::var root;
            const auto result = juce::JSON::parse (text, root);
            if (result.failed()) { into.problems.add (fileName + ": not JSON (" + result.getErrorMessage() + ")"); return; }
            const auto plugin = root.getProperty ("plugin", {}).toString();
            if (plugin != expected) { into.problems.add (fileName + ": \"plugin\" is \"" + plugin + "\", the file name says \"" + expected + "\""); return; }
            if ((int) root.getProperty ("format", 0) != 1) { into.problems.add (fileName + ": \"format\" must be 1"); return; }
            auto* list = root.getProperty ("presets", {}).getArray();
            if (list == nullptr) { into.problems.add (fileName + ": no \"presets\" list"); return; }
            auto& out = into.byId[plugin];
            int index = 0;
            for (auto& item : *list)
            {
                ++index;
                Preset p;
                p.name = item.getProperty ("name", {}).toString().trim();
                p.category = item.getProperty ("category", {}).toString().trim();
                p.description = item.getProperty ("description", {}).toString().trim();
                p.basis = item.getProperty ("basis", {}).toString().trim();
                p.tags = toStrings (item.getProperty ("tags", {}));
                p.formerly = toStrings (item.getProperty ("formerly", {}));
                if (auto* obj = item.getProperty ("values", {}).getDynamicObject())
                    for (auto& kv : obj->getProperties())
                    {
                        if (! (kv.value.isDouble() || kv.value.isInt() || kv.value.isInt64() || kv.value.isBool()))
                        {
                            into.problems.add (fileName + ", preset " + juce::String (index) + " (" + p.name + "): \"" + kv.name.toString() + "\" is not a number");
                            continue;
                        }
                        p.values[kv.name.toString()] = (float) (double) kv.value;
                    }
                if (p.name.isEmpty()) { into.problems.add (fileName + ", preset " + juce::String (index) + ": no name"); continue; }
                out.push_back (std::move (p));
            }
        }

        const PresetFiles& files()
        {
            static const PresetFiles f = []
            {
                PresetFiles pf;
                for (int i = 0; i < TonkoriPresets::namedResourceListSize; ++i)
                {
                    const auto* resource = TonkoriPresets::namedResourceList[i];
                    const juce::String original (TonkoriPresets::getNamedResourceOriginalFilename (resource));
                    if (! original.endsWithIgnoreCase (".json") || original.startsWithIgnoreCase ("factory-chains")) continue;
                    int size = 0;
                    const char* data = TonkoriPresets::getNamedResource (resource, size);
                    if (data == nullptr || size <= 0) { pf.problems.add (original + ": empty"); continue; }
                    parseFile (original, juce::String::fromUTF8 (data, size), pf);
                }
                return pf;
            }();
            return f;
        }
    }

    std::vector<Preset> libraryPresets (const juce::String& pluginId)
    {
        auto& f = files();
        auto it = f.byId.find (pluginId);
        return it != f.byId.end() ? it->second : std::vector<Preset> {};
    }

    juce::StringArray presetFileProblems() { return files().problems; }

    juce::String bundledFile (const juce::String& fileName)
    {
        for (int i = 0; i < TonkoriPresets::namedResourceListSize; ++i)
        {
            const auto* resource = TonkoriPresets::namedResourceList[i];
            if (juce::String (TonkoriPresets::getNamedResourceOriginalFilename (resource)) != fileName) continue;
            int size = 0;
            const char* data = TonkoriPresets::getNamedResource (resource, size);
            return data != nullptr && size > 0 ? juce::String::fromUTF8 (data, size) : juce::String();
        }
        return {};
    }

    juce::StringArray presetFileIds()
    {
        juce::StringArray ids;
        for (auto& kv : files().byId) ids.add (kv.first);
        return ids;
    }

    const juce::StringArray& presetCategories()
    {
        static const juce::StringArray c { "Starting Points", "Vocals", "Drums", "Bass", "Guitars", "Keys & Synths", "Strings & Orchestral",
                                           "Recording & Mics", "Buses & Groups", "Mix Bus", "Mastering", "Post & Dialogue",
                                           "Broadcast & Delivery", "Immersive", "Creative", "Test & Alignment", "Utility" };
        return c;
    }
}
