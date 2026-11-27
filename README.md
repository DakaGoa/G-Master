# G-Master

**A mastering VST3 plugin built for Goa trance.** One window holds tone EQ, glue compression, stereo control, saturation and a brickwall limiter. There's also an **Auto Master** that listens to your track and sets everything up, and a **Kick/Bass Check** that tells you whether the kick and the rolling bassline are fighting.

![G-Master](docs/screenshot.png)

## Features

- **Auto Master.** Press it and play the busiest part of the track (the drop) for about 10 seconds. G-Master analyses the mix and sets:
  - **Tone EQ:** compares your tonal balance against a Goa reference curve, corrects part of the gap, and picks a low cut if there's rumble.
  - **Glue compressor:** threshold from the mix's own level distribution, ratio from its dynamics (peak-to-loudness ratio), and release locked to one 16th note at the track's tempo.
  - **Stereo:** mono-bass frequency from how wide the low end is, and width from stereo correlation.
  - **Loudness:** raises the limiter gain until the output measures your **Target LUFS**. Past about 3 dB of limiting it adds soft clipping on the kick peaks instead of ducking the whole mix.
- **Kick/Bass Check** (tab next to the spectrum)
  - Detects the kick hits and averages the low end (30–150 Hz) over one beat, so you can see the kick and the bass notes on 16ths 2–4.
  - Measures how far the bass drops before each kick, how much louder the kick is than the bass, and how much their low-end spectra overlap.
  - Gives a verdict (**clean / slight overlap / fighting**) with a concrete fix.
  - Takes the tempo from the kicks themselves, so a wrong DAW project tempo doesn't matter.
- **20 Goa presets**, plus **Init**: Goa Classic '96, Modern Goa, Full-On Morning, Dark Night Psy, Acid Lead Shine, Rolling Bass Tight, Psychedelic Wide, Club Loud, Streaming -14 LUFS, Gentle Glue, Analog Warmth, Crisp & Airy, Forest Psy Deep, Progressive Goa, Festival Main Stage, Psybient / Chill, Vintage Tape Goa, Punchy Kick Focus, Transparent Master, Mono-Safe Club.
- **Metering:** BS.1770 loudness (momentary, short-term, integrated), output peak, compressor and limiter gain reduction, stereo correlation. A spectrum analyzer shows input vs. output with a 4.5 dB/oct tilt and the live EQ curve.
- **Pro details**
  - 4× oversampled (linear-phase) saturation and limiting.
  - 1.5 ms lookahead.
  - Latency is reported to the host, and BYPASS is latency-matched and bit-transparent.
  - Resizable UI.

![Kick/Bass Check](docs/kick-bass.png)

## Signal chain

Input → Low cut (24 dB/oct) → Low shelf · Low-mid bell · Presence bell · Air shelf → Glue compressor (RMS, soft knee, 60 Hz sidechain HPF, mix) → Mono bass + Width (M/S) → **[4× oversampled]** Limiter gain → Saturate (soft clip to ceiling) → Lookahead brickwall limiter → Ceiling

## Install (Windows, 64-bit)

1. Download `G-Master-v1.0.0-win64.zip` from [Releases](../../releases).
2. Unzip it and copy the `G-Master.vst3` folder to `C:\Program Files\Common Files\VST3\`.
3. Rescan plugins in your DAW. G-Master shows up under **Fx › Mastering**.

The plugin is stereo in, stereo out. Put it last on the master bus.

## Using it

- **Quick start:** pick a preset close to the style, or press **AUTO MASTER** and play the drop. When it says *Done*, fine-tune by ear.
- **Target LUFS** only drives Auto Master's loudness matching. To change loudness by hand, use **Gain** in the Maximizer.
- **Kick/Bass tab:** play a section with kick and bass. The verdict needs about 8 kicks, and **RESET** starts a new measurement.
- Double-click any knob to reset it. Click the value to type a number. Click the loudness panel to reset integrated loudness and peak hold.

## Build from source

You need CMake 3.22 or newer, Visual Studio 2022 (MSVC) and [JUCE](https://github.com/juce-framework/JUCE) 9.0.x.

```powershell
git clone https://github.com/juce-framework/JUCE.git JUCE
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

If JUCE lives somewhere else, add `-DJUCE_PATH=<path-to-JUCE>` to the first cmake command. The plugin lands in `build/GMaster_artefacts/Release/VST3/G-Master.vst3`.

### Self-test

`GMasterTest` runs the plugin offline on a synthetic Goa groove. It checks:
- every preset stays under its ceiling;
- a limiter stress case;
- the bypass null test;
- kick/bass detection (clean vs. clashing, plus tempo detection);
- Auto Master pausing while bypassed and converging to the target;
- UI snapshots.

```powershell
cmake --build build --config Release --target GMasterTest
build\GMasterTest_artefacts\Release\GMasterTest.exe
```

## Notes and limits

- Auto Master and the Kick/Bass Check use listening heuristics (a reference curve and thresholds). They are a starting point, so trust your ears.
- The PEAK readout is the output sample peak after 4× oversampled limiting. It is not a certified true-peak (dBTP) meter.
- The Kick/Bass Check expects a four-on-the-floor kick, from roughly 100 to 166 BPM.
- Tested on Windows 11 with the offline self-test and a VST3 host loader. Built with JUCE 9.0.2.

## License

G-Master is free and open-source software, licensed under the [GNU Affero General Public License v3.0](LICENSE) (AGPL-3.0).
You may use, study, change and share it. If you distribute it, or a modified version, you must do so under the same license and make the source code available.

G-Master is built with [JUCE](https://juce.com), used under JUCE's AGPLv3 license option.
