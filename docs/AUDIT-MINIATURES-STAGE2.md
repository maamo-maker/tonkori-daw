# Audit: Tonkori Miniatures, stage 2 (the instrument path), 17 Dec 2026

The build prompt (`docs/prompts/BUILD64-MINIATURES.md`, "Audit first") asks five questions before any code. Answers,
read from the code on `engine-64` (Build 69) at 3831708.

## 1. How a Tonkori processor reaches a track, and what makes one an instrument

- Every built-in is a `juce::AudioPluginInstance` (`fx::Processor`, `src/fx/FxCore.h`) in Tonkori's own plug-in format
  (`fx::Format`, registered in `MainComponent.cpp`). The engine hosts it as it hosts an AU or VST3, through
  `te::ExternalPlugin`.
- Today every one says it is an effect: `fillInPluginDescription` sets `isInstrument = false` and two inputs;
  `acceptsMidi()` and `producesMidi()` are false; `processBlock` takes the MIDI buffer and ignores it.
- The engine already does the rest. `ExternalPlugin` gives a plug-in that accepts MIDI each event at its sample
  (`round (time x rate)`, `prepareIncomingMidiMessages`), with all-notes-off and sustain-off on stop and on a jump.
  `isSynth()` follows `isInstrument`, so the track, the record-from list and the session checks see an instrument.
- So the path is ours alone: an `Info` says what kind a processor is (effect, instrument, note tool); the description
  and `acceptsMidi`/`producesMidi` follow it; the block's MIDI reaches the processor; and a shared voice engine plays it.
- Listing: the plug-in library takes an entry's kind from `PluginDescription::isInstrument`
  (`PluginLibrary.h`, line 367), so a built-in that declares itself an instrument appears under Instruments and in
  Track > New Instrument Track's search with no change there.

## 2. Can a note tool sit before an instrument on a MIDI track?

- Yes, in the engine: each plug-in on a track is handed what the one before left in the MIDI buffer
  (`ExternalPlugin::applyToBuffer` writes the plug-in's MIDI back into `bufferForMidiMessages`). A plug-in that
  produces MIDI and puts it there feeds the next.
- In Tonkori's chain, inserts land at the index the menu passes, and the console's EQ and dynamics modules are put at
  index 0 of every track (`src/ui/Console.h`, `indexFor`). **Found:** on a track whose instrument is first, the
  modules land before the instrument, where they process silence and never touch its sound (they are added switched
  off, so nothing is heard today; switched on, they would do nothing). The instrument path fixes this: on a track
  with an instrument, the modules and any effect go after it, and a note tool goes before it. Regression test in
  group 157, written first.
- So Ephemeris can be a stand-alone note tool before an instrument (the prompt's preferred form).

## 3. How a plug-in puts a clip on the timeline

- Built in stage 1: Palimpsest's Lift to Timeline (the capture hook Space introduced). Stage 2 does not need it.

## 4. Where the menu's categories are

- Built-ins: Plug-ins > Tonkori Built-in, one submenu per catalogue category (`src/ui/PluginMenu.h`). An
  "Instruments" category there gives the prompt's menu path. Third-party instruments: the plug-in library's own
  Instruments submenu (`instrumentCategories()`: Synth, Sampler, Drums & Beats, Piano & Keys, Guitar & Strings,
  Other instruments); each Tonkori instrument names the one it belongs to.

## 5. Free self-test groups

- Groups 157 to 164 are free on main and in every open pull request (checked 17 Dec). This plan uses them as the
  prompt's table has them. (165 is Freeze, PR #55; 166 and 167 are on main; 194 is the preamps, PR #74.)

## The order from here

1. Group 157 written, then the instrument path.
2. The instruments in the table's order (Quintile, Nodaline, Drumlin, Levanter, Cantoria, Volery), each with its own
   group written first; then Ephemeris (group 164).
3. Base: `engine-64` (Build 69). The pull request waits for Build 69 to be merged.
