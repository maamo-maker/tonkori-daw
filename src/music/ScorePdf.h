#pragma once
// Build 61, music tools (lane C): printing a MIDI clip's score to PDF. The MIDI editor's own score view draws it
// (what prints is what the score view shows), offscreen at print resolution, onto Letter or A4 pages with margins
// and the title. Pages are cut only in the blank space between systems. The PDF (1.4) is Tonkori's own writer: one
// page per image, each an 8-bit grey image compressed with Flate (zlib), the format every PDF reader opens.

#include <JuceHeader.h>
#include "../midi/MidiEditorViews.h"

namespace tonkori::scorepdf
{
    struct Options
    {
        bool a4 = false;                  // else US Letter
        int dpi = 150;
        double staffSpaceMm = 1.75;       // a staff 7 mm high
        double marginInches = 0.6;
    };

    inline double pageWidthPt (const Options& o)  { return o.a4 ? 595.28 : 612.0; }
    inline double pageHeightPt (const Options& o) { return o.a4 ? 841.89 : 792.0; }

    inline bool isPaper (juce::Colour c) { return c.getBrightness() > 0.82f; }

    inline bool blankRow (const juce::Image::BitmapData& bd, int y, int width)
    {
        for (int x = 0; x < width; ++x) if (! isPaper (bd.getPixelColour (x, y))) return false;
        return true;
    }

    /** The clip's score as page images (white paper, black ink), ready to print. */
    inline std::vector<juce::Image> pages (te::MidiClip& clip, const juce::String& title, const Options& o)
    {
        const int pageW = (int) std::lround (pageWidthPt (o) / 72.0 * o.dpi), pageH = (int) std::lround (pageHeightPt (o) / 72.0 * o.dpi);
        const int margin = (int) std::lround (o.marginInches * o.dpi);
        const int contentW = pageW - 2 * margin;
        const int titleH = title.isNotEmpty() ? (int) std::lround (0.5 * o.dpi) : 0;

        tonkori::midiedit::EditorState st (clip);
        st.view = tonkori::midiedit::View::score;
        tonkori::midiedit::ScoreView view (st);
        view.space = (float) (o.staffSpaceMm / 25.4 * o.dpi);

        // the whole score, as tall as it needs
        juce::Image score;
        int last = 0;
        for (int h = std::max (pageH, 1200); h <= 120000; h *= 2)
        {
            view.setSize (contentW, h);
            score = juce::Image (juce::Image::RGB, contentW, h, true);
            {
                juce::Graphics g (score);
                view.paint (g);
            }
            juce::Image::BitmapData bd (score, juce::Image::BitmapData::readOnly);
            last = 0;
            for (int y = h - 1; y >= 0; --y) if (! blankRow (bd, y, contentW)) { last = y; break; }
            if (last < h - (int) (view.space * 12)) break;
        }
        const int end = last + 2;

        // cut it into pages between systems
        std::vector<juce::Image> out;
        juce::Image::BitmapData bd (score, juce::Image::BitmapData::readOnly);
        int y0 = 0;
        while (y0 < end)
        {
            while (y0 < end && blankRow (bd, y0, contentW)) ++y0;         // a page starts at ink
            if (y0 >= end) break;
            const int avail = pageH - 2 * margin - (out.empty() ? titleH : 0);
            int y1 = std::min (end, y0 + avail);
            if (y1 < end)
            {
                int cut = y1;
                while (cut > y0 + avail / 4 && ! blankRow (bd, cut, contentW)) --cut;
                if (cut > y0 + avail / 4) y1 = cut;
            }
            juce::Image page (juce::Image::RGB, pageW, pageH, true);
            juce::Graphics g (page);
            g.fillAll (juce::Colours::white);
            int top = margin;
            if (out.empty() && title.isNotEmpty())
            {
                g.setColour (juce::Colours::black);
                g.setFont (juce::FontOptions ((float) (0.22 * o.dpi), juce::Font::bold));
                g.drawText (title, margin, margin, contentW, titleH, juce::Justification::centredTop);
                top += titleH;
            }
            // ink only: the paper's tint becomes white
            for (int y = y0; y < y1; ++y)
                for (int x = 0; x < contentW; ++x)
                {
                    const auto c = bd.getPixelColour (x, y);
                    const float b = c.getBrightness();
                    page.setPixelAt (margin + x, top + (y - y0), isPaper (c) ? juce::Colours::white : juce::Colour::greyLevel (juce::jlimit (0.0f, 1.0f, b * 0.9f)));
                }
            out.push_back (page);
            y0 = y1;
        }
        if (out.empty())
        {
            juce::Image page (juce::Image::RGB, pageW, pageH, true);
            juce::Graphics g (page);
            g.fillAll (juce::Colours::white);
            out.push_back (page);
        }
        return out;
    }

    /** Page images as a PDF 1.4 file. */
    inline bool writePdf (const std::vector<juce::Image>& images, const juce::File& f, const Options& o, juce::String& error)
    {
        juce::MemoryOutputStream pdf;
        std::vector<juce::int64> offsets;                // object n at offsets[n - 1]
        auto beginObject = [&] (int n) { while ((int) offsets.size() < n) offsets.push_back (0); offsets[(size_t) n - 1] = pdf.getPosition(); pdf << n << " 0 obj\n"; };
        const auto w = juce::String (pageWidthPt (o), 2), h = juce::String (pageHeightPt (o), 2);
        pdf << "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
        const int n = (int) images.size();
        beginObject (1);
        pdf << "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
        beginObject (2);
        pdf << "<< /Type /Pages /Kids [";
        for (int i = 0; i < n; ++i) pdf << (3 + 3 * i) << " 0 R ";
        pdf << "] /Count " << n << " >>\nendobj\n";
        for (int i = 0; i < n; ++i)
        {
            const int page = 3 + 3 * i, content = page + 1, image = page + 2;
            const auto& img = images[(size_t) i];
            beginObject (page);
            pdf << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " << w << " " << h << "] /Resources << /XObject << /Im0 " << image
                << " 0 R >> >> /Contents " << content << " 0 R >>\nendobj\n";
            const juce::String draw = "q " + w + " 0 0 " + h + " 0 0 cm /Im0 Do Q\n";
            beginObject (content);
            pdf << "<< /Length " << (int) draw.getNumBytesAsUTF8() << " >>\nstream\n" << draw << "endstream\nendobj\n";
            // the image: 8-bit grey, rows top to bottom, compressed
            juce::MemoryOutputStream packed;
            {
                juce::GZIPCompressorOutputStream z (packed, 9);
                juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
                std::vector<juce::uint8> row ((size_t) img.getWidth());
                for (int y = 0; y < img.getHeight(); ++y)
                {
                    for (int x = 0; x < img.getWidth(); ++x) row[(size_t) x] = (juce::uint8) juce::roundToInt (bd.getPixelColour (x, y).getBrightness() * 255.0f);
                    z.write (row.data(), row.size());
                }
                z.flush();
            }
            beginObject (image);
            pdf << "<< /Type /XObject /Subtype /Image /Width " << img.getWidth() << " /Height " << img.getHeight()
                << " /ColorSpace /DeviceGray /BitsPerComponent 8 /Filter /FlateDecode /Length " << (int) packed.getDataSize() << " >>\nstream\n";
            pdf.write (packed.getData(), packed.getDataSize());
            pdf << "\nendstream\nendobj\n";
        }
        const auto xref = pdf.getPosition();
        pdf << "xref\n0 " << (int) offsets.size() + 1 << "\n0000000000 65535 f \n";
        for (auto off : offsets) pdf << juce::String (off).paddedLeft ('0', 10) << " 00000 n \n";
        pdf << "trailer\n<< /Size " << (int) offsets.size() + 1 << " /Root 1 0 R >>\nstartxref\n" << (int) xref << "\n%%EOF\n";
        f.deleteFile();
        if (! f.replaceWithData (pdf.getData(), pdf.getDataSize())) { error = "the PDF cannot be written"; return false; }
        return true;
    }

    /** The clip's score printed to a PDF file. */
    inline bool printClip (te::MidiClip& clip, const juce::File& f, const juce::String& title, const Options& o, juce::String& error)
    {
        return writePdf (pages (clip, title, o), f, o, error);
    }
}
