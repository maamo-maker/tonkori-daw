/*  Tonkori DAW engine self-test (headless).

    1. Null test: a file placed on a track at unity and rendered through the full
       engine (track volume/pan, master volume) must come out bit-identical,
       at 96 kHz and at DXD (352.8 kHz), from both float and 24-bit sources.
    2. DSD: a synthesized DSD64 stream written as DSF and as DSDIFF must decode to
       identical DXD; level, timing (group-delay compensation) and in-band SNR are measured.

    Exit code 0 = all pass. */

#include <JuceHeader.h>
#include "EngineProfile.h"
#include "dsd/DsdDecoder.h"
#include "TaskRunner.h"
#include "ui/ProgressJob.h"
#include "model/ClipFades.h"
#include "safety/Safety.h"
#include "exchange/AafImport.h"
#include "exchange/AafExport.h"
#include "exchange/Omf.h"
#include "exchange/OmfImport.h"
#include "sync/Mtc.h"
#include "sync/Chase.h"
#include "sync/SyncController.h"
#include "engine/VirtualAudioDevice.h"
#include "sync/SessionClock.h"
#include "fx/FxCore.h"
#include "plugins/Sandbox.h"
#include "model/FadeSpec.h"
#include "model/GainLine.h"
#include "model/Timecode.h"
#include "model/Templates.h"
#include "model/Chains.h"
#include <array>
#include <map>

namespace te = tracktion;
using namespace tracktion::literals;

static int failures = 0;

struct HeadlessUI : public te::UIBehaviour
{
    void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& job) override
    {
        tonkori::runJobToCompletion (job);
        if (auto* rt = dynamic_cast<te::Renderer::RenderTask*> (&job); rt != nullptr && rt->errorMessage.isNotEmpty())
            std::cout << "        render error: " << rt->errorMessage << std::endl;
    }
    void showWarningMessage (const juce::String& m) override { std::cout << "        warning: " << m << std::endl; }
};

static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << std::endl;
    if (! ok) ++failures;
}

//==============================================================================
static juce::AudioBuffer<float> readAll (const juce::File& f, double& rate)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return {};
    rate = r->sampleRate;
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    return b;
}

static bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate, int bits)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    juce::WavAudioFormat wav;
    auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (b.getNumChannels()).withBitsPerSample (bits);
    if (bits == 32) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto w = wav.createWriterFor (os, opts);
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

//==============================================================================
static void nullTest (te::Engine& engine, const juce::File& dir, double rate, int sourceBits)
{
    const juce::String label = juce::String (rate / 1000.0, 1) + " kHz, " + (sourceBits == 32 ? "32f" : juce::String (sourceBits) + "-bit") + " source";
    const int n = (int) (rate * 3.0);

    juce::AudioBuffer<float> src (2, n);
    juce::Random rng (1234);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
            src.setSample (c, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.7f);

    auto srcFile = dir.getChildFile ("null_src_" + juce::String ((int) rate) + "_" + juce::String (sourceBits) + ".wav");
    writeWav (srcFile, src, rate, sourceBits);

    // Re-read so the reference is exactly what the file holds (24-bit quantised etc.)
    double r0 = 0;
    auto ref = readAll (srcFile, r0);

    auto editFile = dir.getChildFile ("null_" + juce::String ((int) rate) + ".tracktionedit");
    auto edit = te::createEmptyEdit (engine, editFile);
    edit->ensureNumberOfAudioTracks (1);
    tonkori::EngineProfile::applyToEdit (*edit);
    te::EditFileOperations (*edit).save (true, true, false);   // source paths resolve relative to the saved edit
    auto* track = te::getAudioTracks (*edit).getFirst();
    const auto len = te::TimeDuration::fromSeconds ((double) n / rate);
    auto clip = track->insertWaveClip ("src", srcFile, { { 0_tp, te::TimePosition() + len }, {} }, false);

    auto outFile = dir.getChildFile ("null_out_" + juce::String ((int) rate) + "_" + juce::String (sourceBits) + ".wav");
    outFile.deleteFile();

    te::Renderer::Parameters p (*edit);
    p.tracksToDo = te::toBitSet (te::getAllTracks (*edit));
    p.destFile = outFile;
    p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 32;
    p.sampleRateForAudio = rate;
    p.blockSizeForAudio = 512;
    p.time = { 0_tp, te::TimePosition() + len };
    p.usePlugins = true;
    p.useMasterPlugins = true;
    p.canRenderInMono = false;
    p.ditheringEnabled = false;

    auto rendered = te::Renderer::renderToFile ("null test", p);
    double r1 = 0;
    auto out = readAll (rendered, r1);

    if (out.getNumSamples() == 0)
    {
        check (false, "Null test " + label + ": render produced no file");
        return;
    }

    int64_t differing = 0;
    float maxDiff = 0;
    const int m = juce::jmin (ref.getNumSamples(), out.getNumSamples());

    for (int c = 0; c < juce::jmin (ref.getNumChannels(), out.getNumChannels()); ++c)
        for (int i = 0; i < m; ++i)
        {
            const float d = std::abs (ref.getSample (c, i) - out.getSample (c, i));
            if (d != 0.0f) ++differing;
            maxDiff = juce::jmax (maxDiff, d);
        }

    std::cout << "        rendered " << out.getNumSamples() << " smp @ " << r1 << " Hz, "
              << out.getNumChannels() << " ch; differing samples: " << differing
              << ", max |diff| = " << (maxDiff > 0 ? juce::String (juce::Decibels::gainToDecibels (maxDiff), 1) + " dBFS" : juce::String ("0")) << std::endl;

    check (r1 == rate && m == n && differing == 0, "Null test " + label + ": bit-identical through engine");
}

//==============================================================================
// DSD synthesis: 2nd-order delta-sigma modulator (CIFB), ±1 output.
static std::vector<std::vector<uint8_t>> synthDsd (double dsdRate, double seconds,
                                                   const std::vector<std::pair<double, double>>& toneFreqAmp)
{
    const auto numBits = (int64_t) (dsdRate * seconds);
    std::vector<std::vector<uint8_t>> out;

    for (auto [freq, amp] : toneFreqAmp)
    {
        std::vector<uint8_t> bytes ((size_t) ((numBits + 7) / 8), 0);
        double i1 = 0, i2 = 0, y = 0;

        for (int64_t k = 0; k < numBits; ++k)
        {
            const double x = amp * std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) k / dsdRate);
            i1 += x - y;
            i2 += i1 - 2.0 * y;
            y = i2 >= 0 ? 1.0 : -1.0;
            if (y > 0)
                bytes[(size_t) (k / 8)] |= (uint8_t) (0x80 >> (k % 8));    // MSB first
        }
        out.push_back (std::move (bytes));
    }
    return out;
}

static uint8_t rev (uint8_t b) { uint8_t r = 0; for (int i = 0; i < 8; ++i) if (b & (1 << i)) r |= (uint8_t) (0x80 >> i); return r; }

static void writeDsf (const juce::File& f, const std::vector<std::vector<uint8_t>>& ch, double rate, uint64_t numBits)
{
    f.deleteFile();
    juce::FileOutputStream o (f);
    const uint32_t block = 4096;
    const int nc = (int) ch.size();
    const uint64_t bytesPerCh = ch[0].size();
    const uint64_t blocks = (bytesPerCh + block - 1) / block;
    const uint64_t dataLen = blocks * block * (uint64_t) nc;

    auto le = [&o] (uint64_t v, int n) { for (int i = 0; i < n; ++i) o.writeByte ((char) ((v >> (8 * i)) & 0xff)); };
    o.write ("DSD ", 4); le (28, 8); le (28 + 52 + 12 + dataLen, 8); le (0, 8);
    o.write ("fmt ", 4); le (52, 8); le (1, 4); le (0, 4); le (2, 4); le ((uint64_t) nc, 4);
    le ((uint64_t) rate, 4); le (1, 4); le (numBits, 8); le (block, 4); le (0, 4);
    o.write ("data", 4); le (12 + dataLen, 8);

    for (uint64_t b = 0; b < blocks; ++b)
        for (int c = 0; c < nc; ++c)
            for (uint32_t i = 0; i < block; ++i)
            {
                const auto idx = b * block + i;
                o.writeByte ((char) (idx < bytesPerCh ? rev (ch[(size_t) c][(size_t) idx]) : 0));   // LSB first
            }
}

static void writeDff (const juce::File& f, const std::vector<std::vector<uint8_t>>& ch, double rate)
{
    f.deleteFile();
    juce::FileOutputStream o (f);
    const int nc = (int) ch.size();
    const uint64_t bytesPerCh = ch[0].size();
    const uint64_t dsdLen = bytesPerCh * (uint64_t) nc;

    auto be = [&o] (uint64_t v, int n) { for (int i = n - 1; i >= 0; --i) o.writeByte ((char) ((v >> (8 * i)) & 0xff)); };
    const uint64_t fver = 12 + 4;
    const uint64_t fs = 12 + 4, chnl = 12 + 2 + 4 * (uint64_t) nc, cmpr = 12 + 4 + 1 + 14 + 1;
    const uint64_t prop = 12 + 4 + fs + chnl + cmpr;
    const uint64_t form = 4 + fver + prop + 12 + dsdLen;

    o.write ("FRM8", 4); be (form, 8); o.write ("DSD ", 4);
    o.write ("FVER", 4); be (4, 8); be (0x01050000, 4);
    o.write ("PROP", 4); be (prop - 12, 8); o.write ("SND ", 4);
    o.write ("FS  ", 4); be (4, 8); be ((uint64_t) rate, 4);
    o.write ("CHNL", 4); be (2 + 4 * (uint64_t) nc, 8); be ((uint64_t) nc, 2); o.write ("SLFTSRGT", 4 * (size_t) nc);
    o.write ("CMPR", 4); be (4 + 1 + 14 + 1, 8); o.write ("DSD ", 4); o.writeByte (14); o.write ("not compressed", 14); o.writeByte (0);
    o.write ("DSD ", 4); be (dsdLen, 8);
    for (uint64_t i = 0; i < bytesPerCh; ++i)
        for (int c = 0; c < nc; ++c)
            o.writeByte ((char) ch[(size_t) c][(size_t) i]);
}

// Least-squares fit of a sine at a known frequency; returns amplitude, phase (rad) and the residual.
static void fitSine (const float* x, int n, double rate, double freq, int skip,
                     double& amp, double& phase, std::vector<double>& residual)
{
    double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0;
    for (int i = skip; i < n - skip; ++i)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * freq * i / rate;
        const double s = std::sin (w), c = std::cos (w);
        ss += s * s; sc += s * c; cc += c * c; xs += x[i] * s; xc += x[i] * c;
    }
    const double det = ss * cc - sc * sc;
    const double a = (xs * cc - xc * sc) / det;   // sin coefficient
    const double b = (xc * ss - xs * sc) / det;   // cos coefficient
    amp = std::sqrt (a * a + b * b);
    phase = std::atan2 (b, a);

    residual.assign ((size_t) n, 0.0);
    for (int i = 0; i < n; ++i)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * freq * i / rate;
        residual[(size_t) i] = x[i] - (a * std::sin (w) + b * std::cos (w));
    }
}

// In-band (≤ 20 kHz) RMS of a signal at 352.8 kHz via a windowed-sinc low-pass.
static double inBandRms (const std::vector<double>& x, double rate, int skip)
{
    const int taps = 1023, half = taps / 2;
    const double fc = 20000.0 / rate;
    std::vector<double> h ((size_t) taps);
    double sum = 0;
    for (int k = 0; k < taps; ++k)
    {
        const double t = k - half;
        const double s = t == 0 ? 2 * fc : std::sin (2 * juce::MathConstants<double>::pi * fc * t) / (juce::MathConstants<double>::pi * t);
        const double w = 0.42 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * k / (taps - 1)) + 0.08 * std::cos (4 * juce::MathConstants<double>::pi * k / (taps - 1));
        h[(size_t) k] = s * w; sum += h[(size_t) k];
    }
    for (auto& v : h) v /= sum;

    double acc = 0; int count = 0;
    for (int i = skip + half; i < (int) x.size() - skip - half; i += 3)
    {
        double y = 0;
        for (int k = 0; k < taps; ++k) y += h[(size_t) k] * x[(size_t) (i - half + k)];
        acc += y * y; ++count;
    }
    return std::sqrt (acc / juce::jmax (1, count));
}

static std::map<int, std::array<double, 2>> snrByRate;

static void dsdTest (const juce::File& dir, int multiple)
{
    const double dsdRate = 2822400.0 * multiple;
    const double seconds = 1.0;
    const std::vector<std::pair<double, double>> tones { { 1000.0, 0.5 }, { 3000.0, 0.25 } };
    auto bits = synthDsd (dsdRate, seconds, tones);
    const auto numBits = (uint64_t) (dsdRate * seconds);

    auto dsf = dir.getChildFile ("test_dsd" + juce::String (64 * multiple) + ".dsf");
    auto dff = dir.getChildFile ("test_dsd" + juce::String (64 * multiple) + ".dff");
    writeDsf (dsf, bits, dsdRate, numBits);
    writeDff (dff, bits, dsdRate);

    auto outA = dir.getChildFile ("dsf_out.wav"), outB = dir.getChildFile ("dff_out.wav");
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto ra = tonkori::dsd::convertToDxd (dsf, outA);
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    auto rb = tonkori::dsd::convertToDxd (dff, outB);

    const juce::String label = "DSD" + juce::String (64 * multiple);
    check (ra.ok, label + " DSF decode" + (ra.ok ? "" : ": " + ra.error));
    check (rb.ok, label + " DSDIFF decode" + (rb.ok ? "" : ": " + rb.error));
    if (! ra.ok || ! rb.ok) return;

    std::cout << "        " << ra.source.describe() << " -> " << ra.outputSamples << " smp @ 352.8 kHz in "
              << juce::String ((t1 - t0), 0) << " ms (" << juce::String (seconds * 1000.0 / (t1 - t0), 1) << "x realtime)" << std::endl;

    double rA = 0, rB = 0;
    auto a = readAll (outA, rA), b = readAll (outB, rB);
    const int expected = (int) ((numBits + (uint64_t) (8 * multiple) - 1) / (uint64_t) (8 * multiple));
    check (rA == 352800.0 && a.getNumSamples() == expected, label + " length/rate: " + juce::String (a.getNumSamples()) + " smp (expected " + juce::String (expected) + ")");

    bool identical = a.getNumSamples() == b.getNumSamples() && a.getNumChannels() == b.getNumChannels();
    for (int c = 0; identical && c < a.getNumChannels(); ++c)
        identical = std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * (size_t) a.getNumSamples()) == 0;
    check (identical, label + " DSF and DSDIFF decode bit-identical");

    for (int c = 0; c < 2; ++c)
    {
        double amp = 0, ph = 0;
        std::vector<double> res;
        const auto [freq, targetAmp] = tones[(size_t) c];
        fitSine (a.getReadPointer (c), a.getNumSamples(), 352800.0, freq, 2000, amp, ph, res);

        const double levelErrDb = juce::Decibels::gainToDecibels (amp / targetAmp);
        const double timeErrUs = ph / (2.0 * juce::MathConstants<double>::pi * freq) * 1.0e6;
        const double snr = juce::Decibels::gainToDecibels ((amp / std::sqrt (2.0)) / inBandRms (res, 352800.0, 2000));

        std::cout << "        ch" << c << " " << freq << " Hz: level " << juce::String (levelErrDb, 3) << " dB, timing "
                  << juce::String (timeErrUs, 3) << " us, in-band SNR " << juce::String (snr, 1) << " dB" << std::endl;

        check (std::abs (levelErrDb) < 0.05, label + " ch" + juce::String (c) + " level within 0.05 dB");
        check (std::abs (timeErrUs) < 1.0, label + " ch" + juce::String (c) + " time-aligned within 1 us");
        check (snr > 60.0, label + " ch" + juce::String (c) + " in-band SNR > 60 dB");
        snrByRate[multiple][c] = snr;
    }
}


//==============================================================================
// Fades: every shape rendered through the engine must match its formula sample by sample.
struct DcEdit
{
    std::unique_ptr<te::Edit> edit;
    te::WaveAudioClip* clip = nullptr;
};

static DcEdit makeDcEdit (te::Engine& engine, const juce::File& dir, const juce::String& name, double rate, double seconds, float level)
{
    const int n = (int) (rate * seconds);
    juce::AudioBuffer<float> dc (2, n);
    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (dc.getWritePointer (c), level, n);

    auto src = dir.getChildFile (name + "_dc.wav");
    writeWav (src, dc, rate, 32);

    DcEdit d;
    d.edit = te::createEmptyEdit (engine, dir.getChildFile (name + ".tracktionedit"));
    d.edit->ensureNumberOfAudioTracks (1);
    tonkori::EngineProfile::applyToEdit (*d.edit);
    te::EditFileOperations (*d.edit).save (true, true, false);
    auto* track = te::getAudioTracks (*d.edit).getFirst();
    auto c = track->insertWaveClip ("dc", src, { { 0_tp, te::TimePosition::fromSeconds (seconds) }, {} }, false);
    d.clip = dynamic_cast<te::WaveAudioClip*> (c.get());
    return d;
}

static juce::AudioBuffer<float> renderEdit (te::Engine& engine, te::Edit& edit, const juce::File& out, double rate, double seconds)
{
    out.deleteFile();
    te::Renderer::Parameters p (edit);
    p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
    p.destFile = out;
    p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 32;
    p.sampleRateForAudio = rate;
    p.blockSizeForAudio = 512;
    p.time = { 0_tp, te::TimePosition::fromSeconds (seconds) };
    p.usePlugins = true;
    p.useMasterPlugins = true;
    p.canRenderInMono = false;
    auto f = te::Renderer::renderToFile ("render", p);
    double r = 0;
    return readAll (f, r);
}

static void fadeShapeTests (te::Engine& engine, const juce::File& dir)
{
    const double rate = 48000.0, seconds = 2.0;
    const float level = 0.5f;
    const double inLen = 0.5, outLen = 0.25;
    const int inN = (int) (inLen * rate), outN = (int) (outLen * rate), total = (int) (rate * seconds);

    const char* specs[] = { "linear", "equalPower", "sCurve 0.35", "exponential -0.6", "exponential 0.8",
                            "dBLinear -48", "points damped 25:-12 50:-4 75:-1", "points spline 30:-20 60:-3",
                            "points linear 50:-6" };

    for (auto* specText : specs)
    {
        auto d = makeDcEdit (engine, dir, "fade", rate, seconds, level);
        const auto spec = tonkori::FadeSpec::fromString (specText);
        const auto outSpec = tonkori::FadeSpec::fromString ("equalPower");

        tonkori::fades::setLength (*d.clip, true,  te::TimeDuration::fromSeconds (inLen));
        tonkori::fades::setLength (*d.clip, false, te::TimeDuration::fromSeconds (outLen));
        tonkori::fades::setSpec (*d.clip, true, spec);
        tonkori::fades::setSpec (*d.clip, false, outSpec);

        auto out = renderEdit (engine, *d.edit, dir.getChildFile ("fade_out.wav"), rate, seconds);
        if (out.getNumSamples() < total) { check (false, juce::String ("Fade ") + specText + ": no render"); continue; }

        double maxErr = 0;
        for (int i = 0; i < total; ++i)
        {
            double expected = level;
            if (i < inN)               expected = level * spec.gainAt ((double) i / inN);
            else if (i >= total - outN) expected = level * outSpec.gainAt (1.0 - (double) (i - (total - outN)) / outN);
            maxErr = std::max (maxErr, std::abs ((double) out.getSample (0, i) - expected));
        }

        std::cout << "        " << juce::String (specText).paddedRight (' ', 34) << " max error " << juce::String (maxErr, 8)
                  << "  (" << juce::String (juce::Decibels::gainToDecibels (maxErr / level + 1e-12), 1) << " dB re signal)" << std::endl;
        check (maxErr < 1.0e-4, juce::String ("Fade '") + specText + "' renders its formula (< -74 dB error)");
    }
}

static void fadeToggleTests (te::Engine& engine, const juce::File& dir)
{
    const double rate = 48000.0, seconds = 1.0;
    const float level = 0.5f;
    const int total = (int) (rate * seconds);
    auto d = makeDcEdit (engine, dir, "toggle", rate, seconds, level);
    tonkori::fades::setLength (*d.clip, true, te::TimeDuration::fromSeconds (0.3));
    tonkori::fades::setSpec (*d.clip, true, tonkori::FadeSpec::fromString ("linear"));

    auto on = renderEdit (engine, *d.edit, dir.getChildFile ("t1.wav"), rate, seconds);
    check (std::abs (on.getSample (0, 7200) - level * 0.5f) < 1e-4f, "Fade on: mid-fade sample at half gain");

    tonkori::fades::setFadesOn (*d.clip, false);
    auto off = renderEdit (engine, *d.edit, dir.getChildFile ("t2.wav"), rate, seconds);
    bool flat = true;
    for (int i = 0; i < total; ++i) flat = flat && off.getSample (0, i) == level;
    check (flat, "Fades off: clip plays untouched, bit-exact, fade length kept (" + juce::String (d.clip->getFadeIn().inSeconds(), 2) + " s)");

    const auto lin = tonkori::FadeSpec::fromString ("linear");
    tonkori::fades::setAutoFade (*d.edit, true, 5.0, &lin);
    auto autoOn = renderEdit (engine, *d.edit, dir.getChildFile ("t3.wav"), rate, seconds);
    const int an = (int) (0.005 * rate);
    bool autoOk = std::abs (autoOn.getSample (0, an / 2) - level * 0.5f) < 1e-4f
               && autoOn.getSample (0, an + 10) == level
               && std::abs (autoOn.getSample (0, total - an / 2) - level * 0.5f) < 2e-3f;
    check (autoOk, "Auto-fades on: 5 ms edge fades applied to a clip whose own fades are off");

    tonkori::fades::setAutoFade (*d.edit, false, 5.0);
    tonkori::fades::setFadesOn (*d.clip, true);
    auto back = renderEdit (engine, *d.edit, dir.getChildFile ("t4.wav"), rate, seconds);
    check (std::abs (back.getSample (0, 7200) - level * 0.5f) < 1e-4f, "Fades back on: original fade restored");
}

//==============================================================================
// Live edits: the transport keeps running (hosted device) while clips are changed.
static void liveEditTests (te::Engine& engine, const juce::File& dir)
{
    const double rate = 48000.0;
    const int block = 512;
    const float level = 0.5f;

    auto& hostedIface = engine.getDeviceManager().getHostedAudioDeviceInterface();
    hostedIface.prepareToPlay (rate, block);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    auto d = makeDcEdit (engine, dir, "live", rate, 20.0, level);
    auto& transport = d.edit->getTransport();
    transport.ensureContextAllocated();
    transport.setPosition (0_tp);
    transport.play (false);

    auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    double playedSeconds = 0;
    float lastSample = 0;

    auto runFor = [&] (double seconds)
    {
        const int blocks = (int) std::ceil (seconds * rate / block);
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            hosted.processBlock (buf, midi);
            lastSample = buf.getSample (0, block - 1);
            playedSeconds += block / rate;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
    };

    // Wait until audio flows (graph built), then measure.
    for (int i = 0; i < 400 && std::abs (lastSample - level) > 1e-6f; ++i) runFor (block / rate);
    check (std::abs (lastSample - level) < 1e-6f, "Live: playback running through the hosted device");

    auto waitFor = [&] (std::function<bool (float)> condition, const juce::String& what)
    {
        const double t0 = playedSeconds;
        for (int i = 0; i < 2000; ++i)
        {
            runFor (block / rate);
            if (condition (lastSample))
            {
                std::cout << "        " << what << " heard after " << juce::String ((playedSeconds - t0) * 1000.0, 1) << " ms of playback" << std::endl;
                return true;
            }
        }
        return false;
    };

    // 1. Mute the clip while playing.
    d.clip->setMuted (true);
    check (waitFor ([] (float s) { return s == 0.0f; }, "Clip mute"), "Live: muting a clip while playing takes effect");
    d.clip->setMuted (false);
    check (waitFor ([&] (float s) { return s == level; }, "Clip unmute"), "Live: unmuting while playing takes effect");

    // 2. Change clip gain while playing.
    d.clip->setGainDB (-6.0f);
    const float g6 = level * juce::Decibels::decibelsToGain (-6.0f);
    check (waitFor ([&] (float s) { return std::abs (s - g6) < 1e-5f; }, "Clip gain -6 dB"), "Live: clip gain change while playing takes effect");
    d.clip->setGainDB (0.0f);
    waitFor ([&] (float s) { return s == level; }, "Clip gain 0 dB");

    // 3. Program a long fade-out ahead of the playhead while playing; hear it when we reach it.
    const auto now = transport.getPosition().inSeconds();
    const double fadeStart = now + 1.0, clipEnd = 20.0;
    tonkori::fades::setLength (*d.clip, false, te::TimeDuration::fromSeconds (clipEnd - fadeStart));
    tonkori::fades::setSpec (*d.clip, false, tonkori::FadeSpec::fromString ("linear"));
    runFor (2.0);                                       // now inside the fade
    const float s1 = lastSample;
    const int blocks = 94;                              // exactly 94 × 512 samples later
    for (int b = 0; b < blocks; ++b) runFor (block / rate);
    const float s2 = lastSample;
    const double dt = blocks * block / rate;
    const double measuredSlope = (s2 - s1) / dt;
    const double formulaSlope  = -level / (clipEnd - fadeStart);
    std::cout << "        fade-out programmed live: slope " << juce::String (measuredSlope, 6) << " /s, formula "
              << juce::String (formulaSlope, 6) << " /s (level " << juce::String (s1, 4) << " -> " << juce::String (s2, 4) << ")" << std::endl;
    check (s1 < level && std::abs (measuredSlope - formulaSlope) < 1e-4, "Live: fade programmed during playback plays its curve");

    // 4. Toggle that fade off and on while inside it.
    tonkori::fades::setFadesOn (*d.clip, false);
    check (waitFor ([&] (float s) { return s == level; }, "Fade toggled off"), "Live: toggling fades off mid-fade");
    tonkori::fades::setFadesOn (*d.clip, true);
    check (waitFor ([&] (float s) { return s < level * 0.999f; }, "Fade toggled on"), "Live: toggling fades back on mid-fade");

    // 5. Move the clip away from the playhead while playing.
    d.clip->setStart (transport.getPosition() + te::TimeDuration::fromSeconds (30.0), false, true);
    check (waitFor ([] (float s) { return s == 0.0f; }, "Clip moved away"), "Live: moving a clip while playing takes effect");

    check (transport.isPlaying(), "Live: transport never stopped during the edits");
    transport.stop (false, false);
}

#include "M2Tests.inc"
#include "M5Tests.inc"
#include "M6Tests.inc"
#include "M7Tests.inc"
#include "MidiDetectorsTests.inc"
#include "M8Tests.inc"
#include "M9Tests.inc"
#include "M10Tests.inc"
#include "M11Tests.inc"
#include "M12Tests.inc"
#include "M13Tests.inc"
#include "M14Tests.inc"
#include "M15Tests.inc"
#include "M16Tests.inc"
#include "M17Tests.inc"
#include "M18Tests.inc"
#include "M19Tests.inc"
#include "M20Tests.inc"
#include "M21Tests.inc"
#include "M22Tests.inc"
#include "M23Tests.inc"
#include "M24Tests.inc"
#include "M25Tests.inc"
#include "M26Tests.inc"
#include "M27Tests.inc"
#include "M28Tests.inc"
#include "M29Tests.inc"
#include "M30Tests.inc"
#include "M31Tests.inc"
#include "M32Tests.inc"
#include "M33Tests.inc"
#include "M34Tests.inc"
#include "M35Tests.inc"
#include "M36Tests.inc"
#include "M37Tests.inc"
#include "M38Tests.inc"
#include "M52Tests.inc"
#include "ImmersiveSceneTests.inc"
#include "ImmersiveRendererTests.inc"
#include "ImmersiveOutputTests.inc"
#include "ImmersiveStemsTests.inc"         // lane D: Tonkori Immersive stems (group 80)
#include "ImmersiveSoakTests.inc"
#include "ImmersiveSoakCostTests.inc"
#include "ImmersiveBinauralTests.inc"       // lane D: phase 5, the binaural monitor (group 74)
#include "ImmersiveHeadphonesTests.inc"     // lane D: headphones beside the speakers (group 74)
#include "PrecisionTests.inc"                // main line, 13 Dec: the precision policy, each choice null-tested (group 128)
#include "ImmersiveFoldownTests.inc"
#include "ImmersiveFoldownWideTests.inc"
#include "AmbisonicsTests.inc"
#include "AmbisonicsExtrasTests.inc"
#include "ImmersiveAmbiTests.inc"           // Build 55, main line: the ambisonic bed and B-format in and out (group 81)
#include "ImmersiveLoudnessTests.inc"       // lane D: phase 8, immersive loudness (group 77)
#include "AdmTests.inc"                 // phase 7, ADM in BW64 (lane C, group 76)
#include "AdmMotionTests.inc"           // lane D: ADM movement as automation (group 76)
#include "ImmersivePannerTests.inc"         // phase 4, the panner and the position lanes (main line, group 73)
#include "ImmersivePannerExtrasTests.inc"   // phase 4, lane C's follow-up: the Undo fix, the speakers bounced, the panner's extras (group 73)
// lane D: scripting and Extensions (groups 100 to 102)
#include "ScriptingTests.inc"
// lane B: recording and DSD (groups 90 to 92)
#define TONKORI_RECDSD_ENGINE 1
#include "RecordingDsdTests.inc"
// lane C: interchange (groups 95 and 96)
#include "InterchangeTests.inc"
// lane D, Build 52 part: MIDI learn and MIDI clock out (group 103)
#include "MidiControlTests.inc"
// Build 56: control surfaces (groups 104 to 106)
#include "SurfacesTests.inc"
#include "SurfaceKnobsTests.inc"         // a control surface's knobs on the sends and a plug-in, its jog wheel, its clock (group 260)
#include "StabilityTests.inc"
#include "RenderJobTests.inc"            // lane D: a render job whose clip is gone (group 114)
#include "PresetLibraryTests.inc"          // Build 57, main line: factory presets as data (group 115)            // lane D: stability (groups 113 and 114)
#include "PresetMainTests.inc"             // Build 57, main line: mastering, delivery, meters and generators measured (group 119)
#include "../src/immersive/AmbiConvert.h"
#include "AmbiConvertTests.inc"              // Build 57, main line: File > Convert to Ambisonics (group 121)
#include "../src/model/Duplicate.h"
#include "../src/model/SavePoint.h"
#include "../src/model/MultiEdit.h"
#include "../src/ui/ViewState.h"
#include "../src/ui/KeyProfiles.h"
#include "../src/model/TrackAutomation.h"
#include "../src/model/TrackHeights.h"
#include "TrackAutoHeightsTests.inc"         // main line, 13 Dec: automation on/off from the right-click; track heights and Collapse All (groups 126, 129)
#include "ToolsMultiTests.inc"                // main line, 13 Dec: tools on their first letters, a trim, fade or cut on all selected clips (group 130)
#include "SavePointTests.inc"                // main line, 13 Dec: Save greyed when clean, Undo back to the saved point is clean (group 127)
#include "DuplicateTests.inc"                // main line, 13 Dec: Cmd-D duplicates tracks, clips and time as Live does (group 125)
#include "PresetsDynamicsTests.inc"         // Build 57, lane B: the dynamics presets do what they say (group 116)
#include "PresetsDelayTests.inc"            // Branch 1: the delays' presets do what they say (group 116, the dynamics-and-delays family)
#include "PresetsEqTests.inc"              // Build 57, lane C: EQ, strip and stereo presets measured (group 117)
#include "PresetsSpaceTests.inc"           // Build 57, lane D: the rooms family's presets measured (group 118)            // lane D: stability (groups 113 and 114)
#include "RoomSimTests.inc"               // Build 57, lane D: Space's room simulator and the Tonkori room library (group 120)
#include "KelvinTests.inc"                // Kelvin, the temperature effect: 64-bit throughout, transparent at room temperature (group 140)
#include "TriplePointTests.inc"           // Kelvin renamed Triple Point of specially prepared ocean water: names, emblem, 273.16 K (group 141)
#include "TriplePointSessionTests.inc"    // and in a session: saved as Kelvin, the insert slot, search (group 141)
#include "StressSessionTests.inc"         // Branch 1, the smoothness pass: the 128-track stress session (group 201)
#include "SpeedTests.inc"                 // and the check that fails a slower release (group 202)
#include "UndoDepthTests.inc"            // a session keeps 200 undo steps (group 223)
#include "ManualTests.inc"               // Help > User's Manual: the packed manual and where the app finds it (group 208)
#include "PowerWindowTests.inc"          // Window > Power keeps a click while its tracks change places (group 219)
#include "ResetTests.inc"                // a processor after the engine's reset plays as one just prepared (group 224)
#include "ImportTempoTests.inc"          // an imported file follows the tempo only when it says it is a loop (group 225)
#include "TapHandoverTests.inc"          // a meter tap is never freed while the audio thread is inside it (group 226)
#include "ProgressRelayTests.inc"        // a job's progress reaches its window on the message thread only (group 227)
#include "PerfWatchTests.inc"             // and the performance display's measurements (group 203)
#include "BenchmarkTests.inc"             // and the one-click benchmark (group 204)
#include "PlaySaveTests.inc"              // and what its robot found: playing a session is no edit (group 205)
#include "../src/ui/Motion.h"
#include "FeelTests.inc"                     // Build 63, main line: motion on the display's refresh (group 122)
#include "SplashTests.inc"                // main line, 13 Dec: the loading image (group 190)
#include "LapidaryTests.inc"              // Build 65: Lapidary, the microphone simulator (group 191)
#include "ParhelionTests.inc"              // Halo becomes Parhelion: names, a session saved with Halo, old preset names (group 142)
#include "ui/About.h"
#include "TrademarkTests.inc"              // the trademark notice: About Tonkori DAW, the bundle, where TM goes (group 143)
#include "DryWetTests.inc"                 // Dry/Wet on every effect, lined up, ramped, automatable (group 144)
#include "../src/model/RecordFrom.h"
#include "RecordFromTests.inc"             // main line, 15 Dec: record one track into another, from Pre FX, Post FX or Post Mixer (group 192)
#include "Engine64Tests.inc"              // main line, 16 Dec: 64-bit audio through the whole engine (group 193)
#include "PreampsTests.inc"               // Build 70: Propylaea, the microphone preamps (group 194)
#include "../src/model/RecordStart.h"
#include "RecordStartTests.inc"            // Build 71: where Record starts, from the cursor (group 195)
#include "../src/model/Bypass.h"
#include "BypassTests.inc"                 // Build 71: one bypass per plug-in (group 196)
#include "PreampsSolidTests.inc"           // Build 71: Propylaea held to what the hands do (group 197)
#include "../src/model/DialogFolders.h"
#include "DialogFoldersTests.inc"          // Build 71: dialogs start in the session's folder; exports take its name (group 200)
#include "LapidaryDimTests.inc"            // Build 71: Lapidary dims what does nothing (group 198)
#include "EveryControlTests.inc"           // Build 71: every control of every processor moved while playing (group 199)
#include "SquillaTests.inc"                // Squilla, a mantis shrimp's strike: stage 1, the sound (group 254)
#include "MilnesiumTests.inc"              // Milnesium, a tardigrade: the sound that stops, is held, and comes back (group 275)
#include "PalliumTests.inc"                // Pallium, a vampire squid: the sound turned inside out, and the lights it leaves (group 277)
#include "MesonychTests.inc"               // Mesonych, a colossal squid: a sub bass played from the keys (group 278)
#include "SepiaTests.inc"                  // Sepia, a cuttlefish: the sound hides behind the other tracks, or shows where they leave room (group 279)
#include "PompiliusTests.inc"              // Pompilius, a nautilus: a room of chambers that grow by one ratio, and that gives way (group 280)
#include "EledoneTests.inc"                // Eledone, an octopus: a sound shared out among eight arms, each with a will of its own (group 281)
#include "LateBlocksTests.inc"             // chasing LTC on a sound card whose blocks come late (group 282)
#include "../src/model/TakeAbsorber.h"
#include "RecordOverTests.inc"             // Build 71: recording over a clip replaces it (group 206)
#include "TransportRulesTests.inc"       // where Play and Record start, Loop, Punch and count-in (group 228)
#include "EditorSpeedTests.inc"          // the MIDI editor answers at once: a press, a drag, the picture kept right (group 229)
#include "MidiFunctionsTests.inc"         // the MIDI editor's functions, driven by the mouse and the keys (group 230)
#include "MidiGridTests.inc"              // its grid, Quantise and Humanise, the notes' right-click menu, and what an audit found (group 252)
#include "MidiLookTests.inc"              // its look, measured in its own pictures: the floor, the row's light, a note's body, the keys (group 253)
#include "SessionNotesTests.inc"          // the session's own notes: typed, set, kept in its file (group 231)
#include "ButtonRowTests.inc"             // a row of buttons that rebuilds its panel; drawing with the disk asleep (group 232)
#include "SpectralEditTests.inc"          // spectral editing (group 235)
#include "SharedProjectTests.inc"         // shared projects: stems, each in its maker's name (group 234)
#include "StretchTimeTests.inc"           // stretched and launched audio is on time (group 233)
#include "EditingClickTests.inc"         // no click while editing: edits, jumps, stops, late audio (group 236)
#include "RecordUnderLoadTests.inc"        // a take is whole however busy the Mac was while it was made (group 283)
#include "SplitChannelsTests.inc"       // a movie's channels as they are, named, on tracks of their own (group 240)
#include "ConsolidateRangeTests.inc"       // Build 71: Consolidate over a time selection (group 220)
#include "TakeLaneDeleteTests.inc"         // Build 71: deleting a take lane always works (group 221)
#include "ThumbHoldTests.inc"              // Build 71: a clip stays drawn while it is trimmed (group 222)
#include "LauncherMoreTests.inc"          // the clip launcher: follow actions, recording into a slot, pads, envelopes (group 248)
#include "AudioPriorityTests.inc"         // who gets the processor first: the sound, then the interface (groups 246 and 247)
#include "DeskReadTests.inc"             // Build 67, the mixer: meters, state colours, displays, crisp drawing, folding, pan law (groups 170 to 178)
#include "MiniaturesTests.inc"            // Tonkori Miniatures: the family's rules on all six (group 150)
#include "MiniaturesEffectsTests.inc"     // and each one's figures and presets measured (groups 151 to 156)
#include "InstrumentPathTests.inc"        // Miniatures stage 2: the instrument path (group 157)
#include "QuintileTests.inc"              // and Quintile, the first instrument (group 158)
#include "NodalineTests.inc"              // Nodaline: bars, plates, bowls and bells (group 159)
#include "DrumlinTests.inc"               // Drumlin: eight drums from one membrane (group 160)
#include "LevanterTests.inc"              // Levanter: one breath in one pipe (group 161)
#include "CantoriaTests.inc"              // Cantoria: six singers share out the chord (group 162)
#include "VoleryTests.inc"                // Volery: a flock of small tones (group 163)
#include "EphemerisTests.inc"             // Ephemeris: planets, the note tool (group 164)
#include "NomosTests.inc"                 // Nomos: a wave read as a melody, spoken in a musician's language (group 244)
#include "YeniseiTests.inc"               // Yenisei: the throat singer, and the same mouth for any sound (group 245)
#include "EveryPluginTests.inc"           // every plug-in looked at and listened to (groups 250 and 251)
#include "SpectralPictureTests.inc"       // the Spectral Editor's window shows the sound (group 249)
#include "FrequencyColourTests.inc"       // the colours of what is sounding, everywhere sound is shown (group 255)
#include "FigureTests.inc"                // the machine in every plug-in's window (group 284)
#include "BenthosTests.inc"               // Rumbling in the Benthos: a piece of sea bed that answers (group 285)
#include "DisplayTests.inc"               // what the manual's pictures found: names, contrast, numbers, tooltips (group 207)
#include "SpringtideTensionTests.inc"     // Springtide's Tension turned while it rings: no click (group 169)
#include "TonkoriChelys.h"
#include "ChelysTests.inc"                // Chelys, the strings: violin, viola, cello and contrabass (group 286)
#include "TonkoriDonax.h"
#include "DonaxTests.inc"                 // Donax, the woodwinds, from piccolo to contrabassoon (group 287)
#include "TonkoriCharonia.h"
#include "CharoniaTests.inc"              // Charonia, the brass, from piccolo trumpet to contrabass tuba (group 288)
#include "PrayaTests.inc"                 // Praya, the orchestra: thirteen sections on one keyboard (group 289)
#include "../src/model/AutoModes.h"
#include "FaderKeepsTests.inc"             // a fader keeps what you set: Read until a mode is chosen (group 166)
#include "JobWaitTests.inc"               // what must wait for a job behind its progress window does (group 167)
#include "RobotSettingsTests.inc"         // each robot starts from the settings the first robot found (group 168)
#include "FreezeRoutingTests.inc"        // Build 64, 64.1: Freeze never refuses because of routing (group 165)
#include "FreezeBusTests.inc"            // 64.3: a bus freezes with what feeds it; a changed chain frozen again by Tonkori (group 237)
#include "UniformTrackTests.inc"          // one kind of track, any routing (group 238; uses the freeze tests' helpers)
#include "StemsLongTests.inc"             // Separate Stems on clips of any length, and the memory guard of every job (group 241)
#include "StretchLongTests.inc"           // Detect Tempo, Warp and Time and Pitch on clips of any length (group 242)
#include "ScoreSpeedTests.inc"            // the score of a long clip: laid out when it changes, drawn where it is in sight (group 259)
#include "WholeFilesTests.inc"            // the reference strip, Notes, MXF, spot mics, ambisonics and ADM on files of any length (group 243)
#include "NotesFaultsTests.inc"           // the note editor made right: exports wait, any rate, notes where they are drawn, edits kept (group 261)
#include "NotesDetectTests.inc"           // its detector: the pitch, the attacks, what lies between, the key; kept for the next time (group 262)
#include "NotesInAppTests.inc"             // the notes in the clip itself, with the session's Undo (group 263)
#include "NotesEditingTests.inc"           // what can be done to a note, in the core and with the mouse and the keys (group 264)
#include "NoteBench.inc"                   // --note-bench: what the detector and the render do to sounds that are known, in figures
#include "LayersTests.inc"                 // what a clip is made of, in layers under it (group 266)
#include "NotesLayersTests.inc"            // the notes of one of those layers, moved inside the mix (group 267)
#include "NotesChordsTests.inc"            // every voice of a chord, a line of its own, in the clip (group 268)
#include "StemNetTests.h"                  // the network of the stems as one graph, against its layers (group 271; tests/StemNetTests.cpp)
#include "NotesMidiTests.inc"              // those notes as a MIDI clip, and the sound behind them (group 269)
#include "NotesVoiceTests.inc"             // a sung note at another pitch, made by Tonkori itself, in 64 bits (group 265)
#include "BackupsTests.inc"               // a session's backups and autosaves are its own (group 239)
#include "AiReachTests.inc"               // Claude's reach, Phase 2: the new tools, a short overview at scale, Opus 5.5 (group 210)
#include "AiFollowTests.inc"              // Claude, Phase 1: streaming, waiting when busy, caching, one Undo per plan, the cost and the cap (group 211)
#include "AiWhereTests.inc"               // Claude, Phase 3: the conversation kept with the session, Ask Claude about this (group 212)
// lane B: Speech-to-Text (group 93)
#define TONKORI_SPEECH_ENGINE 1
#include "SpeechTests.inc"
#include "AiVoiceTests.inc"               // Claude, Phase 4: voice beside typing, heard on this Mac (group 213)
#include "LlmHelperTests.inc"             // Tonkori LLM, stage 1: the helper program and the transport (group 214)
#include "LlmLocalTests.inc"              // Tonkori LLM, stage 1: answers in Local, the models, the session first (group 215)
#include "LlmActTests.inc"                // Tonkori LLM, stage 4: acting with a plan first, calls held to their schemas, a fast first answer (group 217)
#include "LlmExamTests.inc"               // Tonkori LLM, stage 4: the exam (group 218)
#include "LlmUpgradeTests.inc"            // and the upgrades (group 218)
#include "GateTests.inc"                  // Tonkori LLM, stage 2: one gate, Unplugged, downloads that resume (group 216)
#include "LibraryTests.inc"               // Tonkori LLM, stage 3: the library, and an answer that looks first (group 219)
#include "LlmAppTests.inc"                // and in the app's own windows: the Assistant, Settings > AI, Licences, the benchmark (group 215)
#include "LibraryAppTests.inc"            // and in the app's own windows: Window > Tonkori LLM, the Assistant, the Library and Notebook pages (group 219)
#include "LlmExamAppTests.inc"            // the exam's desk with the Assistant's real tools, its window, the Upgrades page (group 218)
#include "GateAppTests.inc"               // and in the app's own windows, with the callers that go through it (group 216)
// Build 52: MusicXML (lane C, group 97)
#include "MusicXmlTests.inc"
// Build 57: video (groups 107 to 109)
#include "VideoTracksTests.inc"
// Build 61: music tools (lane C, groups 110 to 112)
#include "MusicToolsTests.inc"
#include "StemBench.inc"

//==============================================================================
/** Whatever ends the program from a thread nobody was looking at says which thread, what it was, and where it was thrown. */
[[noreturn]] static void saysWhere()
{
    juce::String what ("nothing thrown");
    if (const auto e = std::current_exception())
    {
        try { std::rethrow_exception (e); }
        catch (const std::exception& x) { what = x.what(); }
        catch (...) { what = "something else than an exception"; }
    }
    auto* t = juce::Thread::getCurrentThread();
    char name[64] = {};
    ::pthread_getname_np (::pthread_self(), name, sizeof (name));
    std::cout << "  FAIL  The program was ended: " << what << ", on the thread \"" << (t != nullptr ? t->getThreadName() : juce::String (name)) << "\"" << std::endl
              << juce::SystemStats::getStackBacktrace() << std::endl;
    std::abort();
}

int main (int argc, char* argv[])
{
    std::set_terminate (saysWhere);
    juce::ScopedJuceInitialiser_GUI init;

    // Plug-in scan helper mode (the self-test relaunches itself, as the app does).
    {
        juce::StringArray args;
        for (int i = 0; i < argc; ++i) args.add (argv[i]);
        if (args.contains (tonkori::scan::flag)) return tonkori::scan::runChildScan (args);
        if (args.contains (tonkori::stems::trialFlag)) return tonkori::stems::runTrial (args);
        tonkori::stems::trialHelper() = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        if (args.contains (llmstandin::flag)) return llmstandin::run (args);          // Tonkori LLM's scripted helper (groups 214, 215)
        // a plug-in in its own process: the self-test is its own helper, as the app is
        for (auto& a : args)
            if (a.startsWith ("--" + tonkori::sandbox::uid + ":"))
            {
                // (the own-process tests' own plug-in: this helper knows it, the app's helper does not)
                tonkori::sandbox::Worker::moreFormats() = [] (juce::AudioPluginFormatManager& fm) { fm.addFormat (std::make_unique<sandboxtest::ProbeFormat>()); };
                tonkori::sandbox::Worker worker;
                if (! worker.connect (args.joinIntoString (" "))) return 1;
                // Not runDispatchLoop(): on macOS that is [NSApp run], and a program that is not an application has no
                // NSApp, so it returned at once and the helper left as soon as it had connected (build 46 on the Mac).
                while (! worker.hostGone()) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                return 0;
            }
        if (const int i = args.indexOf (sandboxtest::orphanParentFlag); i >= 0) return sandboxtest::orphanParentMain (args[i + 1]);
        if (args.contains (crashChildFlag)) return crashChildMain();
        // diagnostics: what Convert to MIDI finds in audio files (melody, harmony, drums), and the analysis's own view
        if (const int i = args.indexOf ("--note-bench"); i >= 0) return notebench::run (args, i);
        if (const int i = args.indexOf ("--stem-bench"); i >= 0) return stembench::run (args, i);
        if (const int i = args.indexOf ("--purify-bench"); i >= 0) return stembench::purifyRun (args, i);
        if (const int i = args.indexOf ("--analyse-to-midi"); i >= 0)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            for (int k = i + 1; k < args.size(); ++k)
            {
                const juce::File f (args[k]);
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
                if (r == nullptr) { std::cout << f.getFileName() << ": unreadable" << std::endl; continue; }
                const int n = (int) r->lengthInSamples;
                juce::AudioBuffer<float> all ((int) r->numChannels, n);
                r->read (&all, 0, n, 0, true, true);
                juce::AudioBuffer<float> mono (1, n);
                mono.clear();
                for (int c = 0; c < all.getNumChannels(); ++c) mono.addFrom (0, 0, all, c, 0, n, 1.0f / (float) all.getNumChannels());
                std::cout << f.getFileName() << ": " << r->sampleRate << " Hz, " << r->numChannels << " ch, " << juce::String (n / r->sampleRate, 2)
                          << " s, peak " << juce::String (juce::Decibels::gainToDecibels (mono.getMagnitude (0, 0, n)), 1) << " dBFS" << std::endl;
                for (auto kind : { tonkori::a2m::Kind::melody, tonkori::a2m::Kind::harmony, tonkori::a2m::Kind::drums })
                {
                    const auto t0 = juce::Time::getMillisecondCounterHiRes();
                    const auto ev = tonkori::a2m::convert (kind, mono.getReadPointer (0), n, r->sampleRate);
                    juce::String line = "   " + tonkori::a2m::kindName (kind) + ": " + juce::String ((int) ev.size()) + " notes ("
                                        + juce::String (juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - t0)) + " ms)";
                    for (size_t j = 0; j < std::min<size_t> (ev.size(), 12); ++j)
                        line << "  " << tonkori::notes::noteName (ev[j].pitch) << "@" << juce::String (ev[j].start, 2) << "v" << ev[j].velocity;
                    std::cout << line << std::endl;
                }
            }
            return 0;
        }
        if (const int i = args.indexOf (reporttest::childFlag); i >= 0) return reporttest::childMain (args[i + 1]);
    }
    tonkori::EngineProfile::applyGlobal();

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-selftest");
    dir.deleteRecursively();
    dir.createDirectory();

    std::cout << "Tonkori DAW engine self-test" << std::endl;
    tonkori::fx::figure::FigureStage::resting() = true;      // (the machines in the windows stand still while anything else is measured; group 284 lets them go)

    {
        te::Engine engine { "TonkoriSelfTest", std::make_unique<HeadlessUI>(), std::make_unique<tonkori::EngineBehaviour>() };
        tonkori::EngineProfile::applyToEngine (engine);           // 64-bit summing, as the app runs
        engine.getPluginManager().createBuiltInType<LatencyTestPlugin>();
        engine.getPluginManager().createBuiltInType<recordfromtest::GainPlugin>();
        engine.getPluginManager().createBuiltInType<engine64test::SourcePlugin>();
        engine.getPluginManager().createBuiltInType<engine64test::GainPlugin>();
        engine.getPluginManager().createBuiltInType<engine64test::NarrowPlugin>();
        engine.getPluginManager().createBuiltInType<engine64test::ProbePlugin>();
        engine.getPluginManager().pluginFormatManager.addFormat (std::make_unique<tonkori::fx::Format>());
        engine.getPluginManager().pluginFormatManager.addFormat (std::make_unique<tonkori::sandbox::Format>());
        tonkori::fx::registerAll (engine.getPluginManager().knownPluginList);

        // CI machines have no sound card: give the engine a virtual stereo output so
        // tracks have a destination (as they do on a real rig).
        te::HostedAudioDeviceInterface::Parameters hp;
        hp.sampleRate = 96000.0;
        hp.blockSize = 512;
        hp.inputChannels = 0;
        hp.outputChannels = 2;
        engine.getDeviceManager().getHostedAudioDeviceInterface().initialise (hp);

        // TONKORI_ONLY=27,28: run only those groups (quick iteration); the full run does everything.
        const auto only = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("TONKORI_ONLY", {}), ",", {});
        // TONKORI_LEAVE=118,241: a full run that leaves these groups to a second self-test beside it (scripts/self-test-all.sh: the
        // build Mac has three cores, and most of this uses one). Only groups that measure no speed, and no other group's leftovers,
        // can be left; the script looks that each of them did run over there.
        const auto leave = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("TONKORI_LEAVE", {}), ",", {});
        const juce::StringArray canBeLeft { "118", "241", "250", "251", "255" };
        for (auto& n : leave) if (! canBeLeft.contains (n)) check (false, "TONKORI_LEAVE names group " + n + ", which is not one that can be left to another process");
        auto here = [&only, &leave] (bool all, const char* n) { return (all && ! leave.contains (n)) || only.contains (n); };
        // the self-test beside has its home, settings and temporary files to itself (the script puts this file in that home)
        if (const auto mark = juce::SystemStats::getEnvironmentVariable ("TONKORI_HOME_MARK", {}); mark.isNotEmpty())
            check (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (mark).existsAsFile(), "The self-test beside another has a home of its own (" + juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName() + ")");
        // speed is measured with nobody beside: TONKORI_BESIDE is a file that is there while the other one works
        auto alone = []
        {
            const auto busy = juce::SystemStats::getEnvironmentVariable ("TONKORI_BESIDE", {}); if (busy.isEmpty()) return;
            const auto t0 = juce::Time::getMillisecondCounter(); while (juce::File (busy).existsAsFile() && juce::Time::getMillisecondCounter() - t0 < 45u * 60u * 1000u) juce::Thread::sleep (200);
            std::cout << "        alone on this machine, after a wait of " << (juce::Time::getMillisecondCounter() - t0) / 1000 << " s for the self-test beside" << std::endl;
        };
        auto llmHelperGroup = [&]
        {
            std::cout << "[214] Tonkori LLM, the helper and the transport: a private socket file and no network port, still loading, a crash, a silence, Stop, tool calls; the engine itself" << std::endl;
            llmtest::helperTests (dir);
            llmtest::engineTests (dir);
        };
        auto stemsLongGroup = [&]
        {
            std::cout << "[241] Separate Stems on clips of any length: cleaned in blocks, stems on disk, checked before it starts, Cancel within 2 s, and no job may take the Mac's memory" << std::endl;
            stemslongtest::tests (engine, dir);
        };
        auto stretchLongGroup = [&]
        {
            std::cout << "[242] Detect Tempo, Warp and Time and Pitch on clips of any length: read a stretch at a time, under the guard, with Cancel, and the same result" << std::endl;
            stretchlongtest::tests (engine, dir);
        };
        auto wholeFilesGroup = [&]
        {
            std::cout << "[243] Files of any length, read a stretch at a time: the reference strip, Tonkori Notes, the MXF mix, spot mic positions, ambisonics and ADM in and out; the same results" << std::endl;
            wholefilestest::tests (engine, dir);
        };
        auto fxGroups = [&] (bool all)
        {
            if (all || only.contains ("27"))
            {
                std::cout << "[27] Tonkori processors: filters, EQs, dynamics, strips, hosting" << std::endl;
                fxFilterTests();
                fxEqTests();
                fxDynamicsTests();
                fxStripTests();
                fxCommonTests (engine, dir);
            }
            if (all || only.contains ("28"))
            {
                std::cout << "[28] Tonkori processors: MS, delay, flanger, spot aligner, master shaper" << std::endl;
                fxSpatialEffectsTests();
            }
            if (all || only.contains ("29"))
            {
                std::cout << "[29] Tonkori processors: meters, loudness, tone, generator, LTC" << std::endl;
                fxMeterGeneratorTests();
            }
            if (all || only.contains ("30"))
            {
                std::cout << "[30] Redither and offline time and pitch" << std::endl;
                fxDitherTimePitchTests (engine, dir);
            }
            if (all || only.contains ("31"))
            {
                std::cout << "[31] CD mastering: DDP filesets, CD-Text, Red Book checks, SRC, CD image" << std::endl;
                cdDdpTests (dir);
                cdSrcImageTests (engine, dir);
                cdLayoutTests (engine, dir);
            }
            if (all || only.contains ("32"))
            {
                std::cout << "[32] Crash containment: faulting plug-ins, recovery, quarantine, crash reports" << std::endl;
                crashGuardTests (engine, dir);
            }
            if (all || only.contains ("33"))
            {
                std::cout << "[33] AAF import (LibAAF reference files) and session timecode" << std::endl;
                aafTimecodeTests();
                aafImportTests (engine, dir);
            }
            if (all || only.contains ("35"))
            {
                std::cout << "[35] Timecode sync: MTC, MMC, LTC, chase" << std::endl;
                syncTests (dir);
            }
            if (all || only.contains ("34"))
            {
                std::cout << "[34] AAF export: round trip through LibAAF, linked and embedded media, null test" << std::endl;
                monoClipLevelTests (engine, dir);
                aafExportTests (engine, dir);
            }
            if (all || only.contains ("36"))
            {
                std::cout << "[36] OMF: Bento container, export, import" << std::endl;
                omftest::bentoTests (dir);
                omftest::omfExchangeTests (engine, dir);
            }
            if (all || only.contains ("37"))
            {
                std::cout << "[37] RME TotalMix FX: Global OSC with a fake TotalMix, monitoring, record path, bit-exact loopback" << std::endl;
                tmtest::faderLawTests();
                tmtest::clientTests();
                tmtest::bitExactTests();
            }
            if (all || only.contains ("38"))
            {
                std::cout << "[38] Engine precision: 64-bit float summing, best sinc resampling" << std::endl;
                precisiontest::summingTests (engine, dir);
                precisiontest::resamplingTests (engine, dir);
            }
            if (all || only.contains ("39"))
            {
                std::cout << "[39] Measurement: FFT, sweep deconvolution, room correction, calibration noise, clock watch" << std::endl;
                roomtest::fftTests();
                roomtest::roomTests();
                roomtest::noiseTests();
                roomtest::clockTests();
            }
            if (all || only.contains ("40"))
            {
                std::cout << "[40] 64-bit plug-ins; Reverb, Space (convolution), Parhelion (sympathetic strings)" << std::endl;
                spacetest::convolverTests();
                spacetest::precisionPathTests();
                spacetest::reverbTests();
                spacetest::hostTests (engine, dir);
                spacetest::spaceTests (dir);
                spacetest::haloTests();
            }
            if (all || only.contains ("41"))
            {
                std::cout << "[41] Appearance: eight schemes, contrast, Auto by the hour, Modulor ladders, bundled faces" << std::endl;
                themetest::schemeTests();
                themetest::choiceTests();
                themetest::measureAndTypeTests();
            }
            if (all || only.contains ("42"))
            {
                std::cout << "[42] Readable crashes: stack from the signal's registers, thread, build, freeze and stall reports" << std::endl;
                reporttest::tests (dir);
            }
            if (all || only.contains ("43"))
            {
                std::cout << "[43] Editing: a dropped clip overwrites what it lands on; tracks reorder by drag; MIDI editing fuzzed while playing" << std::endl;
                droptest::tests (engine, dir);
                ordertest::tests (engine, dir);
                midiholdtest::tests (engine, dir);
                midifuzz::tests (engine, dir);
            }
            if (all || only.contains ("44"))
            {
                std::cout << "[44] Power: buffer modes, read-ahead, freeze (null test, unfreeze on edit), CPU per plug-in" << std::endl;
                powertest::tests (engine, dir);
            }
            if (all || only.contains ("45"))
            {
                std::cout << "[45] New processors: Compressor, Limiter, Echo, Bridge, Valve, Opto, Passive EQ, Desk" << std::endl;
                newfx::tests();
            }
            if (all || only.contains ("46"))
            {
                std::cout << "[46] Suite: the band split, Multiband Dynamics, Imager, Exciter" << std::endl;
                suitefx::tests();
            }
            if (all || only.contains ("47"))
            {
                std::cout << "[47] AI: modes, the request, the tool exchange, approvals, errors (against a scripted Claude)" << std::endl;
                aitest::tests (dir);
                aitest::dawTests (engine, dir);
            }
            if (all || only.contains ("48"))
            {
                std::cout << "[48] Remove Silence: finding the sounds, cutting a clip, undo, closing gaps, presets" << std::endl;
                silencetest::tests (engine, dir);
            }
            if (all || only.contains ("49"))
            {
                std::cout << "[49] Audio formats: every format written and read back" << std::endl;
                formattest::tests (engine, dir);
            }
            if (all || only.contains ("50"))
            {
                std::cout << "[50] Names from dropped files; knobs' fine steps" << std::endl;
                namestest::tests();
                finetest::tests();
            }
            if (all || only.contains ("51"))
            {
                std::cout << "[51] Automation: shapes in a selection, steps on the grid, a segment moved whole, and what plays; a file that reappears; a send on a full chain; Tonkori Notes beside the installer's; the keys the menu bar may take" << std::endl;
                autoshapetest::tests (engine, dir);
                reappeartest::tests (engine, dir);
                fullchaintest::tests (engine, dir);
                bundledtest::tests (dir);
                menukeystest::tests();
            }
            if (all || only.contains ("52"))
            {
                std::cout << "[52] Video formats: ProRes 4444 XQ, DNxHR 444, HEVC 10-bit, the bits ProRes 4444 keeps, 8K" << std::endl;
                videoformattest::tests (engine, dir);
            }
            if (all || only.contains ("53"))
            {
                std::cout << "[53] The suite, second part: Transient Shaper, De-esser, Dynamic EQ" << std::endl;
                suite2fx::tests();
            }
            if (all || only.contains ("54"))
            {
                std::cout << "[54] Match EQ: a known difference found; amount, range, limits, smoothing; no latency; a reference from a file; the state; no click" << std::endl;
                matchfx::tests (dir);
            }
            if (all || only.contains ("55"))
            {
                std::cout << "[55] The mastering Assistant: what it proposes from figures (level, peaks, tone), and the proposal carried out on a mix" << std::endl;
                masterassist::tests (engine, dir);
            }
            if (all || only.contains ("56"))
            {
                std::cout << "[56] Parameters set from the engine's side (automation, the Assistant): heard, shown, saved, in every processor" << std::endl;
                hostparams::tests (engine, dir);
            }
            if (all || only.contains ("57"))
            {
                std::cout << "[57] Classic Console: the fader's law; the Desk's EQ and dynamics as modules; preloaded, switched in, swapped, undone, saved" << std::endl;
                consoletest::tests (engine, dir);
            }
            if (all || only.contains ("58"))
            {
                std::cout << "[58] Clip envelopes: a curve of the clip's own on any parameter of its track; heard, moved, split, undone, saved" << std::endl;
                clipenvtest::tests (engine, dir);
            }
            if (all || only.contains ("59"))
            {
                std::cout << "[59] Plug-ins in a process of their own: the same sound, parameters both ways, settings, a session, a crash and a hang survived" << std::endl;
                sandboxtest::tests (engine, dir);
            }
            if (all || only.contains ("61"))
            {
                std::cout << "[61] Group tracks: Cmd-G, summing, fold, nesting, drag in and out, ungroup, undo, save" << std::endl;
                grouptest::tests (engine, dir);
            }
            if (all || only.contains ("62"))
            {
                std::cout << "[62] Consolidate: audio rendered as it plays (fader not printed), touching pieces joined, MIDI merged" << std::endl;
                consolidatetest::tests (engine, dir);
            }
            if (all || only.contains ("63"))
            {
                std::cout << "[63] Note chance, velocity range and probability groups (Live 12), a fresh roll each pass" << std::endl;
                notevartest::tests (engine, dir);
            }
            if (all || only.contains ("64"))
            {
                std::cout << "[64] MIDI tools after Live 12: Join, Fit, Deactivate, in-scale transpose, the transformations and generators" << std::endl;
                live12test::tests (engine, dir);
                capturetest::tests (engine, dir);
                chordtest::tests();
            }
            if (all || only.contains ("65"))
            {
                std::cout << "[65] Komplete Kontrol S88 MK3: NI's host protocol, the transport, tracks, banks, knobs and screen" << std::endl;
                kktest::tests (engine, dir);
            }
            if (all || only.contains ("66"))
            {
                std::cout << "[66] Polyphonic notes (Tonkori Notes): a chord's notes found, one muted, moved, turned down, recoloured inside it" << std::endl;
                polytest::tests();
                polyaratest::tests (engine, dir);
                stemcanceltest::tests();
            }
            if (all || only.contains ("261"))
            {
                std::cout << "[261] The note editor: an export waits for the edits, any sample rate, notes sound where they are drawn, one level curve, each note in its own channels, edits kept" << std::endl;
                notesfaults::tests (engine, dir);
            }
            if (all || only.contains ("262"))
            {
                std::cout << "[262] The note editor's detector: 27.5 Hz to 4.2 kHz at any rate, octaves held, notes on their attacks and named by the pitch they hold, sibilants and breaths, the key and the tuning, kept for the next time" << std::endl;
                notesdetect::tests (engine, dir);
            }
            if (all || only.contains ("263"))
            {
                std::cout << "[263] The notes of a recording in the clip itself: the session's Undo, saved and copied with it, each edit at the cost of its note, after the regions and before the warp" << std::endl;
                notesinapp::tests (engine, dir);
            }
            if (all || only.contains ("264")) notesediting::tests (engine, dir);
            if (all || only.contains ("265")) notesvoice::tests (engine, dir);
            if (all || only.contains ("266")) layerstest::tests (engine, dir);
            if (all || only.contains ("267")) noteslayers::tests (engine, dir);
            if (all || only.contains ("268")) noteschords::tests (engine, dir);
            if (all || only.contains ("269")) notesmidi::tests (engine, dir);
            if (all || only.contains ("271"))
            {
                std::cout << "[271] The network of the stems as one graph" << std::endl;
                stemnet::tests (dir, stemslongtest::longRuns(), [] (bool ok, const juce::String& what) { check (ok, what); }, [] (const juce::String& s) { std::cout << "  " << s << std::endl; });
            }
            if (all || only.contains ("67"))
            {
                std::cout << "[67] Build 50: track comments, Duplicate Tracks with options, the Missing Plug-ins report, Tab to Transient, safes and RecordLock, Batch Rename, multi-stem bounce, Commit, live re-render for loudness, solo modes, shuttle, automation modes, pin and hide" << std::endl;
                trackopstest::tests (engine, dir);
                safetest::tests (engine, dir);
                renametest::tests (engine, dir);
                stempolytest::tests (dir);
                committest::tests (engine, dir);
                livemeasuretest::tests (engine, dir);
                solomodetest::tests (engine, dir);
                shuttletest::tests (engine, dir);
                automodetest::tests (engine, dir);
                pinhidetest::tests (engine, dir);
                foldertest::tests (engine, dir);
                logotest::tests (engine, dir);
                linktest::tests (engine, dir);
                renderreadytest::tests (engine, dir);
            }
            if (all || only.contains ("68"))
            {
                std::cout << "[68] Build 51: libraries, presets and delivery" << std::endl;
                librarytest::tests (engine, dir);
                clipgrouptest::tests (engine, dir);
                cliplisttest::tests (engine, dir);
                presettest::tests (engine, dir);
                beatdetectivetest::tests (engine, dir);
                autosnaptest::tests (engine, dir);
                multiexporttest::tests (engine, dir);
                abletonlinktest::tests (engine, dir);
                spotcomputetest::tests (engine, dir);
                recordresettest::tests (engine, dir);
                passdeletetest::tests (engine, dir);
            }
            if (all || only.contains ("100"))
            {
                std::cout << "[100] Scripting: action IDs, command numbers that survive a restart, the macro store and the recorder" << std::endl;
                scripttest::idsAndStores (dir);
            }
            if (all || only.contains ("101"))
            {
                std::cout << "[101] Scripts: a script runs a macro that adds a track, renames it and bounces; the API, errors, the time limit, Stop" << std::endl;
                scripttest::scripts (engine, dir);
            }
            if (all || only.contains ("102"))
            {
                std::cout << "[102] Extensions: the example loads and works; broken ones refused with their reasons; hooks and settings" << std::endl;
                scripttest::extensions (engine, dir);
            }
            if (all || only.contains ("69"))
            {
                std::cout << "[69] Build 52: the prompt's defaults and Build 51's conditional rows" << std::endl;
                processtest::tests (engine, dir);
                contenttest::tests (engine, dir);
                mpetest::tests (engine, dir);
                referencetest::tests (engine, dir);
                takelayouttest::tests (engine, dir);
                windowconfigtest::tests();
                hwinserttest::tests (engine, dir);
            }
            // Tonkori Immersive (Builds 53 to 55), one group per phase: docs/PLAN-52-TO-55.md
            if (all || only.contains ("70"))
            {
                std::cout << "[70] Tonkori Immersive, phase 1: the scene and the speaker layouts" << std::endl;
                immersivescenetest::tests (engine, dir);
            }
            if (all || only.contains ("71"))
            {
                std::cout << "[71] Tonkori Immersive, phase 2: the renderer core (BS.2127's object path against EAR's gains)" << std::endl;
                immersiverenderertest::tests();
            }
            if (all || only.contains ("72"))
            {
                std::cout << "[72] Tonkori Immersive, phase 3: beds, the speaker bus and the monitor" << std::endl;
                immersiveoutputtest::tests (engine, dir);
            }
            if (all || only.contains ("80"))
            {
                std::cout << "[80] Tonkori Immersive stems: every layout from 5.0.2 to 9.1.6, its speakers named in order (iXML and BWF)" << std::endl;
                immersivestemstest::tests (engine, dir);
            }
            if (all || only.contains ("81"))
            {
                std::cout << "[81] Tonkori Immersive ambisonic bed and B-format in and out, through the session" << std::endl;
                immersiveambitest::tests (engine, dir);
            }
            if (all || only.contains ("79"))
            {
                std::cout << "[79] Tonkori Immersive soak: 64 moving objects at 64 samples (TONKORI_SOAK_MINUTES), and the CPU of 128" << std::endl;
                immersivesoakcosttest::tests (engine);            // lane-soak-ci: the object's cost, then the soak
                immersivesoaktest::tests (engine, dir);
            }
            if (all || only.contains ("74"))
            {
                std::cout << "[74] Tonkori Immersive, phase 5: the binaural monitor (SOFA through libmysofa, the shipped KU100 set, personal HRTFs, latency); headphones beside the speakers" << std::endl;
                binauraltest::tests (engine, dir);
                headphonestest::tests (engine, dir);
            }
            if (all || only.contains ("75"))
            {
                std::cout << "[75] Tonkori Immersive, phase 6: fold-down, bass management, speaker solo and the speaker set monitored" << std::endl;
                immersivefoldtest::tests (engine);
                immersivefoldwidetest::tests (engine);          // after Build 55: 9.1.4, 9.1.6 and 22.2 down to 7.1.4
            }
            if (all || only.contains ("78"))
            {
                std::cout << "[78] Tonkori Immersive, phase 9: ambisonics (ambiX to third order, EAR's HOA decoders, B-format files)" << std::endl;
                ambisonicstest::tests (dir);
                ambisonicsextrastest::tests (engine, dir);         // after Build 55: maxRE, NFC, mixed-order FuMa, RF64
            }
            if (all || only.contains ("77"))
            {
                std::cout << "[77] Tonkori Immersive, phase 8: immersive loudness (BS.1770's weights on any layout, up to 24 channels)" << std::endl;
                immersiveloudnesstest::tests();
            }
            if (all || only.contains ("76"))
            {
                std::cout << "[76] Tonkori Immersive, phase 7: ADM in BW64, written and read, against EAR; movement as automation" << std::endl;
                admtest::tests (engine, dir);
                admmotiontest::tests (engine, dir);
            }
            if (all || only.contains ("73"))
            {
                std::cout << "[73] Tonkori Immersive, phase 4: the panner, an automated orbit, and Read, Touch, Latch, Write and Trim on a position lane" << std::endl;
                immersivepannertest::tests (engine, dir);
                immersivepannerextrastest::tests (engine, dir);
            }
        };
        // lane B: recording and DSD
        auto recDsdGroups = [&] (bool all)
        {
            if (all || only.contains ("90"))
            {
                std::cout << "[90] Recorders: two at once to two drives, one start and length, BWF and iXML; a slow and a full drive; DSD from DoP and from PCM" << std::endl;
                recdsdtest::recorderTests (dir);
            }
            if (all || only.contains ("91"))
            {
                std::cout << "[91] DSD record and export: DSF and DSDIFF writers, the modulator at DSD64/128/256, untouched DSD exported bit for bit, edits re-modulated" << std::endl;
                recdsdtest::dsdWriterTests (dir);
                recdsdtest::dsdModulatorTests (dir);
                recdsdtest::dsdExportTests (dir);
                recdsdtest::dsdEngineTests (engine, dir);
            }
            if (all || only.contains ("92"))
            {
                std::cout << "[92] Field recorder: bext and iXML, matching by timecode and metadata, a guide track expanded to a track per channel, undo" << std::endl;
                recdsdtest::fieldTests (dir);
                recdsdtest::fieldEngineTests (engine, dir);
            }
            // Build 57: video
            if (all || only.contains ("107"))
            {
                std::cout << "[107] Video tracks: three tracks with playlists play together in sync, several codecs on a track, satellite and offline tracks" << std::endl;
                videotrackstest::group107 (engine, dir);
            }
            if (all || only.contains ("108"))
            {
                std::cout << "[108] Video: the timecode overlay is the session's timecode, the Video Universe, video editing" << std::endl;
                videotrackstest::group108 (engine, dir);
            }
            if (all || only.contains ("109"))
            {
                std::cout << "[109] Broadcast MXF: IMX (D-10) and DNxHD 440 written and read back; AVC-Intra's encoder declined with the reason" << std::endl;
                videotrackstest::group109 (dir);
            }
            if (all || only.contains ("93"))
            {
                std::cout << "[93] Speech-to-Text: SHA-1, transcripts kept and searched, cuts in the quiet between words; Whisper on the CPU and Core ML; Separate Clip by Word bit-exact, one undo" << std::endl;
                speechtest::coreTests (dir);
                speechtest::recognitionTests (dir);
                speechtest::sessionTests (engine, dir);
            }
        };
        // lane D, Build 52 part: MIDI learn and MIDI clock out
        auto midiControlGroups = [&] (bool all)
        {
            if (all || only.contains ("103"))
            {
                std::cout << "[103] MIDI learn and MIDI clock out: controls learnt and played on an Edit; 24 clocks a quarter note on the tempo map" << std::endl;
                midicontroltest::tests (engine, dir);
            }
            for (int g : { 104, 105, 106 })
                if (all || only.contains (juce::String (g)))
                {
                    std::cout << (g == 104 ? "[104] Control surfaces: HUI through an emulated HUI (faders with touch, mute, solo, pan, transport, banking; motors, LEDs, meters, names, ping)"
                                : g == 105 ? "[105] Control surfaces: Mackie Control through an emulated MCU (and an Extender), the master fader, the display"
                                           : "[106] Control surfaces: banking over the Mixer's strips, renames and deleted tracks, motors and touch, settings, ports kept from the tracks") << std::endl;
                    surfacetest::tests (engine, dir, g);
                }
        };
        // lane D: stability (Beat Detective while playing; fader undo and MTC timing)
        auto stabilityGroups = [&] (bool all)
        {
            if (all || only.contains ("113"))
            {
                std::cout << "[113] Stability: Beat Detective's Conform while the session plays, on an audio thread of its own" << std::endl;
                stabilitytest::tests (engine, dir, 113);
            }
            if (all || only.contains ("114"))
            {
                std::cout << "[114] Stability: a fader drag is one undo step; MIDI timecode stamped at its own time; a render job outlives its clip" << std::endl;
                stabilitytest::tests (engine, dir, 114);
                renderjobtest::tests (engine, dir);
            }
            if (all || only.contains ("122"))
            {
                std::cout << "[122] Feel: the playhead's glide, keys down with the notes and the pedal, glows, eased views, reduced motion" << std::endl;
                feeltest::tests();
            }
            if (all || only.contains ("115"))
            {
                std::cout << "[115] Factory presets: every file, every preset's name, fields, values and sound; the loaded preset, modified, next and previous; yours" << std::endl;
                presetlibrarytest::tests (dir);
            }
            if (all || only.contains ("119"))
            {
                std::cout << "[119] Mastering, delivery, meter and generator presets: ceilings, targets, tones, timecode, word lengths" << std::endl;
                presetmaintest::tests (engine, dir);
            }
            if (all || only.contains ("121"))
            {
                std::cout << "[121] Convert to Ambisonics: mono and stereo files placed, written as ambiX or FuMa, read back, into the session" << std::endl;
                ambiconverttest::tests (engine, dir);
            }
            if (all || only.contains ("125"))
            {
                std::cout << "[125] Cmd-D: duplicate tracks (groups with their members), clips and time, as Ableton Live does" << std::endl;
                duplicatetest::tests (engine, dir);
            }
            if (all || only.contains ("127"))
            {
                std::cout << "[127] Save and the menus as every Mac app has them: Save greyed when clean, Undo back to the saved point is clean, Undo named" << std::endl;
                savepointtest::tests (engine, dir);
            }
            if (all || only.contains ("126"))
            {
                std::cout << "[126] A track's automation on and off from the right-click (the curves kept), Clear in one undo, a node deleted alone" << std::endl;
                trackautotest::automation (engine, dir);
            }
            if (all || only.contains ("129"))
            {
                std::cout << "[129] Track heights as in Live: the selected tracks size together, Option sizes every track, Collapse All and back, saved" << std::endl;
                trackautotest::heights (engine, dir);
            }
            if (all || only.contains ("130"))
            {
                std::cout << "[130] Tools on their first letters (S R G T F C A), no key shared in any set; a trim, fade or cut on one selected clip acts on all of them" << std::endl;
                toolsmultitest::tests (engine, dir);
            }
            if (all || only.contains ("116"))
            {
                std::cout << "[116] Dynamics and delay presets: each one's intent measured on reference loops (gain reduction, attack and tail, gate, de-esser band, ceiling) and on impulses and tones (echo times and levels, combs, all-passes, flanger sweeps), no near-duplicates; the Dynamics gate and look-ahead; the delay's all-pass" << std::endl;
                presetsdynamicstest::tests();
                presetsdelaytest::tests();
            }
            if (all || only.contains ("117"))
            {
                std::cout << "[117] Lane C presets: every EQ curve, strip level, match, mid-side, width and spot delay its description states" << std::endl;
                presetseqtest::tests (dir);
            }
            if (here (all, "118"))
            {
                std::cout << "[118] Rooms family presets: Reverb, Space, Parhelion and Binaural measured as described; nothing clips on the reference loops" << std::endl;
                presetspacetest::tests (engine, dir);
            }
            if (all || only.contains ("120"))
            {
                std::cout << "[120] Room simulator and the Tonkori room library: the physics it rests on, each room's decay measured, presets and IR files" << std::endl;
                roomsimtest::tests (dir);
            }
            if (all || only.contains ("128"))
            {
                std::cout << "[128] Precision policy: float buffers; 64-bit filters, feedback, oscillators, counters, convolution and sums, each choice null-tested at -140 dBFS" << std::endl;
                precisiontest::tests (engine);
            }
            if (all || only.contains ("190"))
            {
                std::cout << "[190] The loading image: the art, every word where the design puts it, the azure display's steps, ready and a click make it go, never for the robots" << std::endl;
                splashtest::tests();
            }
            if (all || only.contains ("191"))
            {
                std::cout << "[191] Lapidary, the microphone simulator: each model within tolerance of its published curve, proximity and angle as the physics says, THD from the published maximum SPL, aliasing, latency, 64-bit, the null" << std::endl;
                lapidarytest::tests();
            }
            if (all || only.contains ("192"))
            {
                std::cout << "[192] Record one track into another: the session's tracks in the input menu from Pre FX, Post FX and Post Mixer, each recorded sample for sample and in time; no loops" << std::endl;
                recordfromtest::tests (engine, dir);
            }
            if (all || only.contains ("193"))
            {
                std::cout << "[193] 64-bit audio through the whole engine: clips, plug-ins, sends, buses and the mix bus; 32-bit only at the device and a 32-bit file" << std::endl;
                engine64test::tests (engine, dir);
            }
            if (all || only.contains ("194"))
            {
                std::cout << "[194] Propylaea, the microphone preamps: each model held to its published figures (gain law, response, distortion, clip point, input noise), aliasing, latency, the Reference null, 64-bit, the audio thread" << std::endl;
                preampstest::tests();
            }
            if (all || only.contains ("195"))
            {
                std::cout << "[195] Record starts at the cursor: stopped, the take begins where the cursor was put; with pre-roll, Loop, Punch and a count-in" << std::endl;
                recordstarttest::tests (engine, dir);
            }
            if (all || only.contains ("196"))
            {
                std::cout << "[196] One bypass per plug-in: the console and the effect's window share one switch, one undo step, kept with the session, older sessions moved onto it" << std::endl;
                bypasstest::tests (engine, dir);
            }
            if (all || only.contains ("198"))
            {
                std::cout << "[198] Lapidary: what the window dims changes nothing, what it leaves lit changes the sound" << std::endl;
                lapidarydimtest::tests();
            }
            if (all || only.contains ("199"))
            {
                std::cout << "[199] Every control of every Tonkori processor, moved while the sound plays: finite, and no overshoot past the settled levels" << std::endl;
                everycontroltest::tests();
            }
            if (all || only.contains ("254"))
            {
                std::cout << "[254] Squilla, a mantis shrimp's strike: the spring, the blow, the bubble's second blow, the low voice, the layers and the true-peak ceiling; its window, the animal in three dimensions" << std::endl;
                squillatest::tests();
                squillawindowtest::tests();
            }
            if (all || only.contains ("275"))
            {
                std::cout << "[275] Milnesium, a tardigrade: the sound dries, stops and is held, and a drop of water brings it back where it stopped; the walk, the radiation; its window, the animal in three dimensions" << std::endl;
                milnesiumtest::tests();
                milnesiumwindowtest::tests();
            }
            if (all || only.contains ("277"))
            {
                std::cout << "[277] Pallium, a vampire squid: the quiet comes forward and the loud sinks, what has ended glows on, the cloud, the snow; its window, the animal in three dimensions" << std::endl;
                palliumtest::tests();
                palliumwindowtest::tests();
            }
            if (all || only.contains ("278"))
            {
                std::cout << "[278] Mesonych, a colossal squid: a sub bass whose bottom goes round the filter, its hooks, its two voices and its ladder; its window, the animal in three dimensions" << std::endl;
                mesonychtest::tests();
                mesonychwindowtest::tests();
            }
            if (all || only.contains ("279"))
            {
                std::cout << "[279] Sepia, a cuttlefish: it hides behind the other tracks or shows where they leave room, its three patterns, its wave, its ink; its window, the animal in three dimensions" << std::endl;
                sepiatest::tests();
                sepiawindowtest::tests();
            }
            if (all || only.contains ("286"))
            {
                std::cout << "[286] Chelys: the four strings in tune and on time, slurs, sections, rooms, the recordings fetched and taken up, an export" << std::endl;
                chelystest::tests (engine, dir);
            }
            if (all || only.contains ("287"))
            {
                std::cout << "[287] Donax: the nine woodwinds in tune and on time, the tubes, the tongue, the breath, lines and chords, the picture pressed, the recordings fetched and taken up, an export" << std::endl;
                donaxtest::tests (engine, dir);
            }
            if (all || only.contains ("288"))
            {
                std::cout << "[288] Charonia: the seven brass in tune and on time, valves and slides, rips, mutes and swells, the picture pressed and dragged, the recordings fetched and taken up, an export" << std::endl;
                charoniatest::tests (engine, dir);
            }
            if (all || only.contains ("289"))
            {
                std::cout << "[289] Praya: the orchestra, who of its thirteen sections plays which note, in tune, block sizes, swells, sections sent out and called back, its window, an export" << std::endl;
                prayatest::tests (engine, dir);
            }
            if (all || only.contains ("280"))
            {
                std::cout << "[280] Pompilius, a nautilus: its chambers, each longer than the last by one ratio, its liquid, its depth, and how it gives way; its window, the animal in three dimensions" << std::endl;
                pompiliustest::tests();
                pompiliuswindowtest::tests();
            }
            if (all || only.contains ("284"))
            {
                std::cout << "[284] Figures: a machine in every plug-in's window that does what the plug-in does, and whose parts are its controls" << std::endl;
                figuretest::tests();
            }
            if (all || only.contains ("285"))
            {
                std::cout << "[285] Rumbling in the Benthos, a piece of sea bed that answers: each burrow on its ring, the ground, the rumbles, the colony and its day; its window, the sea bed in three dimensions" << std::endl;
                benthostest::tests();
            }
            if (all || only.contains ("281"))
            {
                std::cout << "[281] Eledone, an octopus: its eight shares by pitch or by hit, each arm's own place, pitch and delay, the touch, the cords, the will and the grip; its window, the animal in three dimensions" << std::endl;
                eledonetest::tests();
                eledonewindowtest::tests();
            }
            if (all || only.contains ("282"))
            {
                std::cout << "[282] Chasing LTC on a sound card whose blocks come late, and then back to back: the timecode and the transport are compared on the card's own time" << std::endl;
                lateblockstest::tests (engine, dir);
            }
            if (all || only.contains ("200"))
            {
                std::cout << "[200] File dialogs start in the open session's folder; an export takes the session's name as it is now, and the name typed for it" << std::endl;
                dialogfolderstest::tests (dir);
            }
            if (all || only.contains ("220"))
            {
                std::cout << "[220] Consolidate over a time selection: every clip under it on every track it covers, cut at its edges, sounding the same; one Undo" << std::endl;
                consolidaterangetest::tests (engine, dir);
            }
            if (all || only.contains ("221"))
            {
                std::cout << "[221] Deleting a take lane always works: the lanes close up, the comp's take follows, 50 deletes land, each one Undo" << std::endl;
                takelanedeletetest::tests (engine, dir);
            }
            if (all || only.contains ("209"))
            {
                std::cout << "[209] Window > Power: a click on Freeze is kept while the tracks change places" << std::endl;
                powerwindowtest::tests (engine, dir);
            }
            if (all || only.contains ("208"))
            {
                std::cout << "[208] Help > User's Manual: one file, whole, that needs no connection; found in the app" << std::endl;
                manualtest::tests (dir);
            }
            if (all || only.contains ("223"))
            {
                std::cout << "[223] Undo: a session keeps 200 steps (the engine's default is 30), the oldest kept whole" << std::endl;
                undodepthtest::tests (engine, dir);
            }
            if (all || only.contains ("224"))
            {
                std::cout << "[224] Reset: every processor, after the engine's reset (as before every export), plays as one just prepared, bit for bit" << std::endl;
                resettest::tests();
                resettest::exportTests (engine, dir);
            }
            if (all || only.contains ("225"))
            {
                std::cout << "[225] Import: a clip follows the session's tempo only when its file says it is a loop (an explicit bpm in its name, or its own loop data)" << std::endl;
                importtempotest::tests (engine, dir);
            }
            if (all || only.contains ("226"))
            {
                std::cout << "[226] Meter taps: never freed while the audio thread is inside one" << std::endl;
                taphandovertest::tests (engine);
            }
            if (all || only.contains ("227"))
            {
                std::cout << "[227] Progress windows: a job's progress reaches its window on the message thread only" << std::endl;
                progressrelaytest::tests();
            }
            if (all || only.contains ("228"))
            {
                std::cout << "[228] One rule for the transport: Play and Record start at the cursor, Loop shapes the pass, every pass is kept, a count-in is the click alone" << std::endl;
                transportrulestest::tests (engine, dir);
            }
            if (all || only.contains ("230"))
            {
                std::cout << "[230] The MIDI editor's functions, one by one: the cursor, selecting, Draw, moving, splitting, the view" << std::endl;
                midifunctionstest::tests (engine, dir);
            }
            if (all || only.contains ("252"))
            {
                std::cout << "[252] The MIDI editor: the grid's values, Quantise to a value, Humanise, the right-click menu, and the faults an audit found" << std::endl;
                midigridtest::tests (engine, dir);
            }
            if (all || only.contains ("253"))
            {
                std::cout << "[253] The MIDI editor's look: the floor tells its rows apart, the row under the pointer is lit, a note has a body, the keys a front" << std::endl;
                midilooktest::tests (engine, dir);
            }
            if (all || only.contains ("231"))
            {
                std::cout << "[231] The session's own notes: typed on the pad, titles, headings and bold, kept in the session's file" << std::endl;
                sessionnotestest::tests (engine, dir);
            }
            if (all || only.contains ("232"))
            {
                std::cout << "[232] A click that builds its panel again; drawing with the session's disk asleep" << std::endl;
                buttonrowtest::tests (engine, dir);
            }
            if (all || only.contains ("233"))
            {
                std::cout << "[233] Stretched and launched audio keeps its time" << std::endl;
                stretchtimetest::tests (engine, dir);
            }
            if (all || only.contains ("260"))
            {
                std::cout << "[260] Control surfaces: the knobs on the sends and on a plug-in's parameters, the jog wheel with scrub and shuttle, the clock; Mackie Control, its Extender and HUI" << std::endl;
                surfaceknobs::tests (engine, dir);
            }
            if (all || only.contains ("234"))
            {
                std::cout << "[234] Shared projects: stems delivered, each in its maker's name" << std::endl;
                sharedtest::tests (engine, dir);
            }
            if (all || only.contains ("235"))
            {
                std::cout << "[235] Spectral editing: a region changes what is in it, and nothing else" << std::endl;
                spectraltest::tests (engine, dir);
            }
            if (all || only.contains ("236"))
            {
                std::cout << "[236] No click while editing: the clip being heard edited, the playhead moved, Stop, late audio" << std::endl;
                editingclicktest::tests (engine, dir);
            }
            if (all || only.contains ("283"))
            {
                std::cout << "[283] Recording while the Mac is busy: every sample that came in is in the take" << std::endl;
                recordunderload::tests (dir);
            }
            if (all || only.contains ("222"))
            {
                std::cout << "[222] A clip stays drawn while it is trimmed: a stretched clip's new proxy is shown only when ready, the last ready waveform held until then" << std::endl;
                thumbholdtest::tests (engine, dir);
            }
            if (all || only.contains ("207"))
            {
                std::cout << "[207] What the manual's pictures found: whole names, words that can be read in every scheme, buttons beside each other, whole numbers, tooltips in every window" << std::endl;
                displaytest::tests (engine, dir);
            }
            if (all || only.contains ("206"))
            {
                std::cout << "[206] Recording over a clip replaces it on the main lane as the stop returns; the clip is kept whole on a take lane; saved; Undo" << std::endl;
                recordovertest::tests (engine, dir);
            }
            if (all || only.contains ("197"))
            {
                std::cout << "[197] Propylaea held to what the hands do: Rupert's high-pass, no spike or click from any switch, step or knob, Saul's pad, dimmed means dead, noise heard, at random under the rails" << std::endl;
                preampsolidtest::tests();
            }
            if (all || only.contains ("140"))
            {
                std::cout << "[140] Kelvin (now Triple Point): 64-bit throughout, transparent from 273.15 to 293.15 K, 0 K holds, echo at the speed of sound, noise with T, no allocation" << std::endl;
                kelvintest::tests();
            }
            if (all || only.contains ("201"))
            {
                std::cout << "[201] The 128-track stress session: its shape (tracks, buses, groups, clips, inserts, sends, automation, markers), it plays, it saves and opens again the same" << std::endl;
                stresstest::tests (engine, dir);
                speedquiet::leavesTheMessageThreadFree ("201", engine);
            }
            if (all || only.contains ("202"))
            {
                std::cout << "[202] Speed: a release more than 15 % slower than the kept baseline fails (render and open the stress session, each the quickest of seven rounds, against a reference)" << std::endl;
                alone();
                speedtest::tests (engine, dir);
                speedquiet::leavesTheMessageThreadFree ("202", engine);
            }
            // (here and not beside 230: it holds the editor to a frame of the screen, so it too is measured with nobody beside)
            if (all || only.contains ("229"))
            {
                std::cout << "[229] The MIDI editor answers at once: 2,000 notes in view, pressed and dragged, and the picture kept right" << std::endl;
                alone();
                editorspeedtest::tests (engine, dir);
            }
            if (all || only.contains ("203"))
            {
                std::cout << "[203] Performance display: the audio blocks against their deadline, the display's refreshes and stalls (made-up windows and clock)" << std::endl;
                perfwatchtest::tests();
                speedquiet::leavesTheMessageThreadFree ("203", engine);
            }
            if (all || only.contains ("204"))
            {
                std::cout << "[204] Benchmark: its paragraph names every figure, the runs are kept, the offline part makes, opens and renders the stress session" << std::endl;
                benchtest::tests (engine, dir);
                speedquiet::leavesTheMessageThreadFree ("204", engine);
            }
            if (all || only.contains ("205"))
            {
                std::cout << "[205] Playing is no edit: automated faders and pans following their curves leave Save greyed; a fader moved by hand does not" << std::endl;
                playsavetest::tests (engine, dir);
                speedquiet::leavesTheMessageThreadFree ("205", engine);
            }
            if (all || only.contains ("141"))
            {
                std::cout << "[141] Triple Point (was Kelvin): the names, the full title, the emblem, 273.16 K marked and transparent, a session saved as Kelvin, search" << std::endl;
                triplepointtest::tests();
                triplepointtest::sessionTests (engine, dir);
            }
            if (all || only.contains ("142"))
            {
                std::cout << "[142] Parhelion (was Halo): the name, a session saved with Halo, the plug-in list, search, the old preset and chain names" << std::endl;
                parheliontest::tests (engine, dir);
            }
            if (all || only.contains ("143"))
            {
                std::cout << "[143] Trademarks: the owner constant, About Tonkori DAW, the bundle's copyright, TM only where it belongs, Tonkori Triple Point outside the app, docs/TRADEMARKS.md" << std::endl;
                trademarktest::tests();
            }
            if (all || only.contains ("144"))
            {
                std::cout << "[144] Dry/Wet on every effect: 100% the effect bit for bit, 0% the input exactly past its latency, the blend in phase, automated and saved" << std::endl;
                drywettest::tests (engine, dir);
            }
            // Build 67, the mixer that reads at a glance
            for (int g = 170; g <= 178; ++g)
                if (all || only.contains (juce::String (g)))
                {
                    std::cout << "[" << g << "] " << deskreadtest::title (g) << std::endl;
                    deskreadtest::tests (engine, dir, g);
                }
            if (all || only.contains ("150"))
            {
                std::cout << "[150] Tonkori Miniatures, the family: the six effects and the instruments: 64-bit, the serial (kept, Recast and Undo, Exact), hands and their automation, safe, Mix at zero (effects), the face" << std::endl;
                minitest::tests (engine, dir);
            }
            if (all || only.contains ("169"))
            {
                std::cout << "[169] Springtide's Tension turned (or Exact switched) while the tank rings: no click, no level of its own; at a steady tension what it was, to under -140 dBFS" << std::endl;
                springtidetensiontest::tests();
            }
            for (int g = 151; g <= 156; ++g)
                if (all || only.contains (juce::String (g)))
                {
                    static const char* names[] { "Earthshine", "Permeance", "Springtide", "Escapement", "Noctiluca", "Palimpsest" };
                    std::cout << "[" << g << "] Miniature: " << names[g - 151] << ", its figures and its presets measured" << std::endl;
                    minieffects::tests (g, engine, dir);
                }
            if (all || only.contains ("157"))
            {
                std::cout << "[157] The instrument path: notes at their samples, A4 at 440 Hz, sustain, bend, all notes and sound off, a stolen voice without a click, MIDI holding a Miniature's hand, the console after an instrument" << std::endl;
                instrumentpathtest::tests (engine, dir);
            }
            if (all || only.contains ("158"))
            {
                std::cout << "[158] Quintile: an instrument of the family, in tune within 1 cent, a middle pluck without even harmonics, open strings in sympathy, Decay as stated, the presets, a note through the engine at its sample" << std::endl;
                quintiletest::tests (engine, dir);
            }
            if (all || only.contains ("159"))
            {
                std::cout << "[159] Nodaline: every shape's modes at their ratios, a strike on a node, decay by Material, the presets, a strike at its sample, a bowed note" << std::endl;
                nodalinetest::tests (engine, dir);
            }
            if (all || only.contains ("160"))
            {
                std::cout << "[160] Drumlin: the membrane's modes, a harder hit starting higher as stated, louder never quieter, the presets, the notes and the face" << std::endl;
                drumlintest::tests (engine, dir);
            }
            if (all || only.contains ("161"))
            {
                std::cout << "[161] Levanter: a straight bore's odd harmonics, a cone's all, in tune over three octaves, silence under the threshold, legato, the Breath hand" << std::endl;
                levantertest::tests (engine, dir);
            }
            if (all || only.contains ("162"))
            {
                std::cout << "[162] Cantoria: the bass's and soprano's formants, every singer in range, the least movement from chord to chord, the presets" << std::endl;
                cantoriatest::tests (engine, dir);
            }
            if (all || only.contains ("163"))
            {
                std::cout << "[163] Volery: Pull at full gathers every tone within 2 cents in 2 s; one tone to 64 within 1 dB; the presets" << std::endl;
                volerytest::tests (engine, dir);
            }
            if (all || only.contains ("164"))
            {
                std::cout << "[164] Ephemeris: every note within a sample of its crossing, Kepler's quarter-turns, the serial, Hold, the presets, in the engine before Quintile" << std::endl;
                ephemeristest::tests (engine, dir);
            }
            if (all || only.contains ("244"))
            {
                std::cout << "[244] Nomos: a wave's shape played as a melody on its samples, four sequencers, MIDI in, memory keys and padlocks; the tongues told apart, each composer's method kept; in the engine" << std::endl;
                nomostest::tests (engine, dir);
            }
            if (all || only.contains ("259"))
            {
                std::cout << "[259] The score of a long clip: its bars laid out when they change, only the lines in sight drawn, the same picture" << std::endl;
                scorespeedtest::tests (engine, dir);
            }
            if (all || only.contains ("245"))
            {
                std::cout << "[245] Yenisei: one overtone clear of the rest, chosen by hand, by the keys or by a wave; the five styles; the same mouth for any sound; sung by Nomos in the engine" << std::endl;
                yeniseitest::tests (engine, dir);
            }
            if (all || only.contains ("249"))
            {
                std::cout << "[249] The Spectral Editor's window: a picture of the sound, for every kind of clip" << std::endl;
                spectralpicturetest::tests (engine, dir);
                spectralpicturetest::colourTests (engine, dir);
            }
            if (here (all, "250"))
            {
                std::cout << "[250] Every plug-in's window: nothing covered, nothing too small, every control connected" << std::endl;
                everyplugintest::windowTests();
                everyplugintest::wordTests();
            }
            if (here (all, "251"))
            {
                std::cout << "[251] Every plug-in: Bypass passes the sound through, and every control changes something" << std::endl;
                everyplugintest::bypassTests();
                everyplugintest::deadControlTests();
            }
            if (here (all, "255"))
            {
                std::cout << "[255] Frequency colours: in every plug-in's spectrum and history, the goniometers, the meter bridge" << std::endl;
                frequencycolourtest::tests (engine, dir);
                frequencycolourtest::letterTests();
            }
            if (all || only.contains ("166"))
            {
                std::cout << "[166] A fader keeps what you set: a session plays automation back and writes none until a mode is chosen" << std::endl;
                faderkeepstest::tests (engine, dir);
            }
            if (all || only.contains ("167"))
            {
                std::cout << "[167] What must wait for a job behind its progress window does (a session opened during an export)" << std::endl;
                jobwaittest::tests();
            }
            if (all || only.contains ("168"))
            {
                std::cout << "[168] Each robot starts from the settings the first robot found: the app's own put back, the engine's left alone" << std::endl;
                robotsettingstest::tests (dir);
            }
            if (all || only.contains ("165"))
            {
                std::cout << "[165] Freeze never refuses because of routing: sends, headphone mixes, racks and bus outputs stay live; one undo step each way" << std::endl;
                freezeroutingtest::tests (engine, dir);
            }
            if (all || only.contains ("237"))
            {
                std::cout << "[237] A bus freezes with what feeds it, and a frozen track whose chain changed is frozen again by Tonkori, in the same undo step" << std::endl;
                freezebustest::tests (engine, dir);
            }
            if (all || only.contains ("238"))
            {
                std::cout << "[238] One kind of track, any routing: any track plays and sends into any other; loops refused; stems and commits of routed tracks" << std::endl;
                uniformtest::tests (engine, dir);
            }
            if (all || only.contains ("248"))
            {
                std::cout << "[248] Clip launcher: follow actions, recording into a slot and hearing it from that very sample, pads, envelopes on launched clips" << std::endl;
                launchermoretest::tests (engine, dir);
            }
            if (all || only.contains ("246"))
            {
                std::cout << "[246] Priority: the threads that make the sound are the real-time ones, not the one that draws the windows; helpers in every way of keeping them" << std::endl;
                audioprioritytest::tests (engine, dir);
            }
            if (only.contains ("247"))
            {
                std::cout << "[247] Priority, measured: a session played while the interface draws (on request only)" << std::endl;
                audioprioritytest::measure (engine, dir);
            }
            if (only.contains ("241")) stemsLongGroup();             // (the full run does it near the start: see there)
            if (only.contains ("242")) stretchLongGroup();
            if (only.contains ("243")) wholeFilesGroup();
            if (all || only.contains ("270"))
            {
                std::cout << "[270] Convert to MIDI hears chords, a whole kit and a lead: on recordings of instruments it never learnt from" << std::endl;
                mididetectors::tests();
            }
            if (all || only.contains ("239"))
            {
                std::cout << "[239] Backups and autosaves: each session lists, goes back to and tidies up its own" << std::endl;
                backupstest::tests (dir);
            }
            if (all || only.contains ("210"))
            {
                std::cout << "[210] Claude's reach: presets, automation, routing, fades, freeze, tempo, markers, one track measured; a short overview at scale; Opus 5.5 by default" << std::endl;
                aireach::tests (engine, dir);
            }
            if (all || only.contains ("211"))
            {
                std::cout << "[211] Claude, answers you can follow and trust: streaming, waiting when busy, prompt caching, one Undo per plan, the cost and the US$5 daily cap" << std::endl;
                aifollow::tests (engine, dir);
            }
            if (all || only.contains ("212"))
            {
                std::cout << "[212] Claude where you work: the conversation kept beside the session, carried by Save As, never the key; Ask Claude about a track, a clip, a plug-in or the selection" << std::endl;
                aiwhere::tests (engine, dir);
            }
            if (all || only.contains ("213"))
            {
                std::cout << "[213] Claude by voice: hold Talk, speak, let go; heard on this Mac by Whisper, only the words leave and only in Advise or Act" << std::endl;
                aivoice::tests (dir);
            }
            if (only.contains ("214")) llmHelperGroup();             // (the full run does it first: see there)
            if (all || only.contains ("240"))
            {
                std::cout << "[240] A movie's channels: none mixed or lost, each named, and split onto tracks of their own" << std::endl;
                splitchannelstest::tests (engine, dir);
            }
            if (all || only.contains ("215"))
            {
                std::cout << "[215] Tonkori LLM answers in Local: any subject, marked when from memory; the folder and the models, a slow drive, the copy, the memory; the session first; Check This Mac" << std::endl;
                llmtest::localTests (dir);
                llmtest::appTests (dir);
            }
            if (all || only.contains ("217"))
            {
                std::cout << "[217] Tonkori LLM acts: a plan first always, one Undo; a call that does not fit is handed back once; eight steps at most; its instructions read once" << std::endl;
                llmtest::actTests (dir);
                llmtest::actEngineTests (dir);
                llmtest::actAppTests (engine, dir);
            }
            if (all || only.contains ("218"))
            {
                std::cout << "[218] The exam and the upgrades: the paper, the marking, a scripted model that passes and one that fails, two side by side; a newer model beside the old, Go Back" << std::endl;
                llmtest::examTests (dir);
                llmtest::upgradeTests (dir);
                llmtest::examAppTests (engine, dir);
            }
            if (all || only.contains ("219"))
            {
                std::cout << "[219] Tonkori LLM's library: the reader, the shelves, the owner's own books, the manuals, the notebook, an answer that looks first, its window" << std::endl;
                librarytest::tests (dir);
                librarytest::appTests (dir);
            }
            if (all || only.contains ("216"))
            {
                std::cout << "[216] Unplugged: one gate for every connection that leaves the Mac, the switch, downloads that resume" << std::endl;
                gatetest::tests (dir);
                gatetest::appTests (dir);
            }
        };
        // lane C: interchange
        auto interchangeGroups = [&] (bool all)
        {
            if (all || only.contains ("95"))
            {
                std::cout << "[95] Interchange lists: CMX EDL, FCP 7 XML, FCPXML and AES31 ADL written and read back, every clip within one sample; other applications' lists read" << std::endl;
                interchangetest::listTests (engine, dir);
            }
            if (all || only.contains ("96"))
            {
                std::cout << "[96] MXF audio and the AAF for Media Composer: OP-Atom written and read bit for bit, the AAF's mobs named by the MXF UMIDs, read back within one sample" << std::endl;
                interchangetest::mxfTests (engine, dir);
            }
        };
        if (! only.isEmpty())
        {
            fxGroups (false);
            recDsdGroups (false);
            interchangeGroups (false);
            midiControlGroups (false);
            stabilityGroups (false);
            if (only.contains ("97")) { std::cout << "[97] MusicXML: scores written and read back note for note, other applications' files, a session through MusicXML" << std::endl; musicxmltest::tests (engine, dir); }
            musictoolstest::tests (engine, dir, only, false);
            // the note-detection groups, alone (they otherwise run only in the full pass)
            if (only.contains ("21")) { std::cout << "[21] Tonkori Notes engine (pitch, notes, edits, rendering)" << std::endl; notesTests(); }
            if (only.contains ("23")) { std::cout << "[23] Convert melody / harmony / drums to MIDI" << std::endl; audioToMidiTests(); convertInEditTests (engine, dir); }
            std::cout << (failures == 0 ? "ALL PASS" : juce::String (failures) + " FAILURE(S)") << std::endl;
            return failures == 0 ? 0 : 1;
        }

        // First, while this process is small. By the end the self-test holds nearly 7 GB of the build Mac's 8, and a language
        // model beside that is a case the app itself declines: the engine took nine times as long there, and went silent.
        llmHelperGroup();
        wholeFilesGroup();                   // it measures memory: while there is little of it held
        stretchLongGroup();                  // and so does this one
        if (! leave.contains ("241")) stemsLongGroup();                    // and so does this one, which runs the real stem models where they are: for the same reason

        std::cout << "[1] Null tests (render through track + master at unity)" << std::endl;
        nullTest (engine, dir, 96000.0, 32);
        nullTest (engine, dir, 96000.0, 24);
        nullTest (engine, dir, 352800.0, 32);

        std::cout << "[3] Fade curves: engine output vs formula, sample by sample" << std::endl;
        fadeShapeTests (engine, dir);

        std::cout << "[4] Fade toggles (per clip on/off, session auto-fades)" << std::endl;
        fadeToggleTests (engine, dir);

        std::cout << "[5] Edits while the transport runs" << std::endl;
        hp.sampleRate = 48000.0;
        engine.getDeviceManager().getHostedAudioDeviceInterface().initialise (hp);
        liveEditTests (engine, dir);

        std::cout << "[7] Clip gain line" << std::endl;
        gainLineTests (engine, dir);
        std::cout << "[8] Crossfades: splice point, length, alignment (null tests)" << std::endl;
        crossfadeTests (engine, dir);
        std::cout << "[9] Take lanes and comping" << std::endl;
        takeLaneTests (engine, dir);
        std::cout << "[10] Plug-in delay compensation" << std::endl;
        pdcTests (engine, dir);
        std::cout << "[11] Stems" << std::endl;
        stemTests (engine, dir);
        std::cout << "[12] Time-stretch and pitch" << std::endl;
        stretchTests (engine, dir);
        std::cout << "[19] Source-destination editing (Pyramix 2/3/4-point)" << std::endl;
        sourceDestTests (engine, dir);
        std::cout << "[18] Colour waveforms and Find Similar Sound" << std::endl;
        spectralColourTests (engine, dir);
        std::cout << "[15] Video import / export" << std::endl;
        videoTests (engine, dir);
        std::cout << "[22] Tonkori Notes plug-in (live correction; ARA in the engine)" << std::endl;
        notesPluginTests (engine, dir);
        std::cout << "[23] Convert melody / harmony / drums to MIDI" << std::endl;
        audioToMidiTests();
        convertInEditTests (engine, dir);
        std::cout << "[24] MIDI tools and score layout" << std::endl;
        midiToolsTests (engine, dir);
        std::cout << "[25] Automation lanes" << std::endl;
        automationTests (engine, dir);
        std::cout << "[26] Tempo map and warp" << std::endl;
        tempoWarpTests (engine, dir);
        fxGroups (true);
        recDsdGroups (true);
        interchangeGroups (true);
        midiControlGroups (true);
        stabilityGroups (true);
        std::cout << "[97] MusicXML: scores written and read back note for note, other applications' files, a session through MusicXML" << std::endl;
        musicxmltest::tests (engine, dir);
        musictoolstest::tests (engine, dir, only, true);
    }

    std::cout << "[16] Plug-in library (dedupe, versions, categories, search)" << std::endl;
    pluginLibraryTests();
   #if JUCE_MAC
    macAudioUnitScanTests();
   #endif
    std::cout << "[21] Tonkori Notes engine (pitch, notes, edits, rendering)" << std::endl;
    notesTests();
    std::cout << "[20] Background recording (rolling segments, mirror, read-back)" << std::endl;
    backgroundRecorderTests (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-selftest"));
    std::cout << "[17] Pro meters: VU, PPM, RMS / K-System, correlation, true peak" << std::endl;
    meterTests();
    std::cout << "[13] Loudness (ITU-R BS.1770-4, EBU 3341/3342)" << std::endl;
    loudnessTests();
    std::cout << "[14] Round-trip latency measurement" << std::endl;
    latencyProbeTests();

    std::cout << "[6] DSD -> DXD decoding" << std::endl;
    dsdTest (dir, 1);
    dsdTest (dir, 2);
    dsdTest (dir, 4);

    // The test modulator is 2nd-order, so its in-band noise falls 15 dB per doubling of the
    // DSD rate. If the decoder had its own noise floor, the gain would flatten out.
    for (int c = 0; c < 2; ++c)
    {
        const double gain = snrByRate[4][c] - snrByRate[1][c];
        std::cout << "        ch" << c << " SNR gain DSD64 -> DSD256: " << juce::String (gain, 1) << " dB (2nd-order theory: 30.1 dB)" << std::endl;
        check (gain > 27.0, "Decoder is transparent: SNR tracks the modulator (ch" + juce::String (c) + ")");
    }

    // Last, as it cannot be undone in this process: once the app is quitting, a long job (an export, a render) is not
    // started. After JUCE's quit message the message loop handles nothing, so the job's progress window would never
    // close and the app would spin for good: a quit, then an export whose file dialog finished just after it, froze
    // the app this way (the chaos robot, build 48). A watchdog fails the check if it hangs anyway.
    {
        std::cout << "[60] A long job asked for while the app quits" << std::endl;
        std::atomic<bool> finished { false };
        std::thread guard ([&finished]
        {
            for (int i = 0; i < 150 && ! finished.load(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (100));
            if (! finished.load())
            {
                std::cout << "  FAIL  A long job asked for while the app quits: it started, and its window never closed (stopped after 15 s)" << std::endl;
                std::_Exit (1);
            }
        });
        juce::MessageManager::getInstance()->stopDispatchLoop();          // what quit() does
        bool ran = false;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const bool ok = tonkori::runWithProgress ("Export", [&ran] (std::function<bool (double)>) { ran = true; return true; });
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        finished = true;
        guard.join();
        check (! ok && ! ran && tonkori::progressWasCancelled() && ms < 1000.0,
               "A long job asked for while the app quits is not started, and counts as cancelled (" + juce::String (ms, 1) + " ms)");
    }

    std::cout << (failures == 0 ? "ALL PASS" : juce::String (failures) + " FAILURE(S)") << std::endl;
    if (juce::SystemStats::getEnvironmentVariable ("TONKORI_KEEP_TEST_FILES", {}).isEmpty())
        dir.deleteRecursively();
    return failures == 0 ? 0 : 1;
}
