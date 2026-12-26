#pragma once

#include <JuceHeader.h>

/*  What is wrong with a tool's input, by the tool's own schema, in words the model can put right; empty when nothing is.
    The engine already holds a call to the schema's form while the model writes it (group 214). This is the second lock: it is
    Tonkori's, it holds for every model and every engine, and it knows the limits a grammar does not (a number's range). */

namespace tonkori::llm
{
    inline juce::String misfit (const juce::var& schema, const juce::var& value, const juce::String& where = {})
    {
        const auto here = where.isEmpty() ? juce::String ("the input") : where;
        const auto type = schema["type"].toString();
        const bool number = value.isInt() || value.isInt64() || value.isDouble();
        const bool whole = value.isInt() || value.isInt64() || (value.isDouble() && juce::approximatelyEqual ((double) value, std::floor ((double) value)));
        auto shown = [&value] { return juce::JSON::toString (value, true).substring (0, 60); };
        if (type == "object" && value.getDynamicObject() == nullptr) return here + " is not a set of named values";
        if (type == "array" && value.getArray() == nullptr) return here + " is not a list";
        if (type == "string" && ! value.isString()) return here + " is not a text: " + shown();
        if (type == "boolean" && ! value.isBool()) return here + " is not true or false: " + shown();
        if (type == "number" && ! number) return here + " is not a number: " + shown();
        if (type == "integer" && ! (number && whole)) return here + " is not a whole number: " + shown();
        if (auto* allowed = schema["enum"].getArray(); allowed != nullptr && ! allowed->contains (value))
        {
            juce::StringArray s; for (auto& a : *allowed) s.add (a.toString());
            return here + " is \"" + value.toString() + "\", and must be one of: " + s.joinIntoString (", ");
        }
        if (number)
        {
            const auto lo = schema["minimum"], hi = schema["maximum"];
            if (! lo.isVoid() && (double) value < (double) lo) return here + " is " + value.toString() + ", and the least it can be is " + lo.toString();
            if (! hi.isVoid() && (double) value > (double) hi) return here + " is " + value.toString() + ", and the most it can be is " + hi.toString();
        }
        if (auto* list = value.getArray())
        {
            const auto least = schema["minItems"], most = schema["maxItems"];
            if (! least.isVoid() && list->size() < (int) least) return here + " has " + juce::String (list->size()) + " entries, and needs " + least.toString();
            if (! most.isVoid() && list->size() > (int) most) return here + " has " + juce::String (list->size()) + " entries, and takes " + most.toString() + " at most";
            for (int i = 0; i < list->size(); ++i) if (const auto w = misfit (schema["items"], list->getReference (i), here + ", entry " + juce::String (i + 1)); schema["items"].isObject() && w.isNotEmpty()) return w;
        }
        if (auto* o = value.getDynamicObject(); o != nullptr && type == "object")
        {
            const auto properties = schema["properties"];
            if (auto* needed = schema["required"].getArray()) for (auto& n : *needed) if (! o->hasProperty (n.toString())) return "\"" + n.toString() + "\" is missing";
            for (auto& p : o->getProperties())
            {
                const auto its = properties[p.name];
                if (! its.isObject()) { if (properties.isObject()) return "there is no \"" + p.name.toString() + "\" to give"; continue; }
                if (const auto w = misfit (its, p.value, "\"" + p.name.toString() + "\""); w.isNotEmpty()) return w;
            }
        }
        return {};
    }
}
