#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../llm/LlmModels.h"
#include "../llm/library/Shelves.h"
#include "../llm/library/Books.h"

/*  Help > Licences: every part of Tonkori that others made, its licence and where it comes from; and, for Tonkori LLM, the
    weights behind each model. The one place in the app where a model or its maker is named. */

namespace tonkori::ui
{
    struct Licence { const char* name; const char* licence; const char* what; const char* where; };

    inline const std::vector<Licence>& licences()
    {
        static const std::vector<Licence> all {
            { "Tracktion Engine", "GPL-3.0", "the audio engine", "https://github.com/Tracktion/tracktion_engine" },
            { "JUCE", "AGPL-3.0", "the interface, the plug-in formats and the devices", "https://juce.com" },
            { "Rubber Band Library", "GPL-2.0-or-later", "time stretching", "https://breakfastquay.com/rubberband/" },
            { "FFmpeg", "LGPL-2.1-or-later", "video, and audio files", "https://ffmpeg.org" },
            { "LAME", "LGPL-2.0-or-later", "MP3", "https://lame.sourceforge.io" },
            { "Opus", "BSD-3-Clause", "Opus", "https://opus-codec.org" },
            { "LibAAF", "GPL-2.0-or-later", "reading AAF", "https://github.com/agfline/LibAAF" },
            { "Ableton Link", "GPL-2.0-or-later", "playing in time with other apps", "https://github.com/Ableton/link" },
            { "Asio", "BSL-1.0", "used by Link", "https://github.com/chriskohlhoff/asio" },
            { "ARA SDK", "Apache-2.0", "Melodyne and other ARA editors", "https://github.com/Celemony/ARA_SDK" },
            { "demucs.cpp", "MIT", "Separate Stems", "https://github.com/sevagh/demucs.cpp" },
            { "Demucs v4, the weights", "MIT", "Separate Stems", "https://github.com/facebookresearch/demucs" },
            { "Eigen", "MPL-2.0", "used by Separate Stems and Convert to MIDI", "https://eigen.tuxfamily.org" },
            { "ggml", "MIT", "used by Separate Stems and Speech-to-Text", "https://github.com/ggml-org/ggml" },
            { "E-GMD and Groove, Google Magenta", "CC BY 4.0", "drummers' playing Convert to MIDI's drum finder learnt from", "https://magenta.withgoogle.com/datasets/e-gmd" },
            { "GuitarSet, Q. Xi and others", "CC BY 4.0", "guitar playing Convert to MIDI's note finder learnt from", "https://guitarset.weebly.com" },
            { "MusicNet, J. Thickstun and others", "CC BY 4.0", "classical recordings the note finder learnt from", "https://zenodo.org/records/5120004" },
            { "Slakh2100, E. Manilow and others", "CC BY 4.0", "bands both learnt from", "http://www.slakh.com" },
            { "VocalSet, J. Wilkins and others", "CC BY 4.0", "singers the note finder learnt from", "https://zenodo.org/records/1193957" },
            { "POP909, Z. Wang and others", "MIT", "songs, as notes, that both learnt from", "https://github.com/music-x-lab/POP909-Dataset" },
            { "whisper.cpp", "MIT", "Speech-to-Text", "https://github.com/ggml-org/whisper.cpp" },
            { "Whisper, the weights", "MIT", "Speech-to-Text", "https://github.com/openai/whisper" },
            { "llama.cpp", "MIT", "Tonkori LLM's engine, in a helper program of its own", "https://github.com/ggml-org/llama.cpp" },
            { "libzim", "GPL-2.0-or-later", "reading the encyclopedias of Tonkori LLM's library, in a helper program of its own", "https://github.com/openzim/libzim" },
            { "Xapian", "GPL-2.0-or-later", "finding words in the library", "https://xapian.org" },
            { "ICU", "Unicode-3.0", "used by libzim", "https://icu.unicode.org" },
            { "Zstandard", "BSD-3-Clause", "used by libzim", "https://github.com/facebook/zstd" },
            { "liblzma (XZ Utils)", "0BSD", "used by libzim", "https://tukaani.org/xz/" },
            { "SQLite", "public domain", "the system's own: reading the jazz solos", "https://sqlite.org" },
            { "libmysofa", "BSD-3-Clause", "reading SOFA files", "https://github.com/hoene/libmysofa" },
            { "The KU 100 head's measurements, TH K\xc3\xb6ln", "CC BY-SA 3.0", "the binaural monitor", "https://github.com/hoene/libmysofa (tests/FHK_HRIR_L2354.sofa)" },
            { "SOYUZ Microphones Open Technical Dataset", "CC BY 4.0", "Lapidary's curves", "https://github.com/Soyuzmicrophones/soyuz-microphones-open-data" },
            { "Weimar Jazz Database, The Jazzomat Research Project", "ODbL-1.0", "how often improvisers do what they do: Nomos' measured tongues (the derived tables are under the same licence)", "https://jazzomat.hfm-weimar.de" },
            { "TinySOL, C.-E. Cella and others, Ircam", "CC BY 4.0", "notes of the violin, viola, cello and contrabass that Chelys is made from, of the flute, oboe, clarinet and bassoon that Donax is, and of the horn, trumpet, trombone and tuba that Charonia is, analysed and played anew; Praya's orchestra is made of all three", "https://doi.org/10.5281/zenodo.3685367" },
            { "Karoryfer x bigcat cello, D. Smolken double bass, VSCO 2 Community Edition", "CC0 1.0", "Chelys' short and plucked notes, Donax' and Charonia's short ones, and how Charonia's mutes sound", "https://github.com/sfzinstruments" },
            { "pyaaf2", "MIT", "the AAF class model", "https://github.com/markreidvfx/pyaaf2" },
            { "Instrument Sans, Geist Mono, Bravura", "OFL-1.1", "the typefaces and the music font", "https://openfontlicense.org" } };
        return all;
    }

    /** The whole page, as text. */
    inline juce::String licencesText()
    {
        juce::String t ("Tonkori DAW is built with the work of others. Each part keeps its own licence.\n");
        for (auto& l : licences())
            t << "\n" << juce::String::fromUTF8 (l.name) << ", " << l.licence << "\n    " << l.what << "\n    " << l.where << "\n";
        t << "\n\nTonkori LLM\n\nThe weights are not in the app: you download them. Each is a conversion, by a third party, of the weights named here.\n";
        for (auto& m : llm::models())
            if (m.role != llm::Role::ci)
                t << "\n" << m.name << ": " << m.weights << ", by " << m.maker << ", " << m.licence << "\n    " << m.page << "\n    " << m.file << "\n";
        t << "\n\nTonkori LLM's library\n\nThe shelves are not in the app: you download them, and each keeps its licence.\n";
        for (auto& r : llm::shelfRows())
            if (r.read != llm::ShelfRow::Read::builtIn) t << "\n" << r.name << ": " << r.licence << "\n    from " << r.from << "\n    " << (r.page.isNotEmpty() ? r.page : r.isSeries() ? r.folder : r.link) << "\n";
        for (auto& m : llm::manualRows())
            if (m.release.isNotEmpty()) t << "\nThe manual of " << m.program << ": " << m.licence << "\n    from " << m.maker << "\n    " << m.page << "\n";
        return t;
    }

    class LicencesPanel : public juce::Component
    {
    public:
        LicencesPanel()
        {
            setComponentID ("licences");
            text.setMultiLine (true); text.setReadOnly (true); text.setScrollbarsShown (true); text.setCaretVisible (false);
            text.setFont (font (13.5f));
            text.setText (licencesText(), false);
            addAndMakeVisible (text);
            setSize (640, 620);
        }
        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }
        void resized() override { text.setBounds (getLocalBounds().reduced (12)); }
    private:
        juce::TextEditor text;
    };
}
