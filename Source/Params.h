#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace gm
{
namespace id
{
    inline constexpr auto input       = "input";
    inline constexpr auto lowCut      = "lowCut";
    inline constexpr auto lowGain     = "lowGain";
    inline constexpr auto lowFreq     = "lowFreq";
    inline constexpr auto lmGain      = "lmGain";
    inline constexpr auto lmFreq      = "lmFreq";
    inline constexpr auto presGain    = "presGain";
    inline constexpr auto presFreq    = "presFreq";
    inline constexpr auto airGain     = "airGain";
    inline constexpr auto airFreq     = "airFreq";
    inline constexpr auto compThresh  = "compThresh";
    inline constexpr auto compRatio   = "compRatio";
    inline constexpr auto compAttack  = "compAttack";
    inline constexpr auto compRelease = "compRelease";
    inline constexpr auto compMix     = "compMix";
    inline constexpr auto width       = "width";
    inline constexpr auto monoBass    = "monoBass";
    inline constexpr auto drive       = "drive";
    inline constexpr auto limGain     = "limGain";
    inline constexpr auto ceiling     = "ceiling";
    inline constexpr auto limRelease  = "limRelease";
    inline constexpr auto target      = "target";
    inline constexpr auto bypass      = "bypass";
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto add = [&] (const char* pid, const char* name, NormalisableRange<float> r, float def,
                    std::function<String (float)> toText)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (
            ParameterID { pid, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([toText] (float v, int) { return toText (v); })));
    };
    // String (v, 0) would mean "full precision" in JUCE, so whole numbers are rounded explicitly
    auto unit = [] (const char* u, int decimals) { return [u, decimals] (float v) { return (decimals == 0 ? String (roundToInt (v)) : String (v, decimals)) + u; }; };
    auto dbSigned = [] (float v) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; };
    auto hz = [] (float v) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    auto skewed = [] (float lo, float hi, float centre) { NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r; };

    add (id::input,       "Input",         { -24.0f, 24.0f, 0.1f }, 0.0f, dbSigned);
    add (id::lowCut,      "Low Cut",       skewed (10.0f, 60.0f, 25.0f), 20.0f, hz);
    add (id::lowGain,     "Low",           { -12.0f, 12.0f, 0.1f }, 0.0f, dbSigned);
    add (id::lowFreq,     "Low Freq",      skewed (30.0f, 300.0f, 90.0f), 90.0f, hz);
    add (id::lmGain,      "Low-Mid",       { -12.0f, 12.0f, 0.1f }, 0.0f, dbSigned);
    add (id::lmFreq,      "Low-Mid Freq",  skewed (120.0f, 1200.0f, 380.0f), 320.0f, hz);
    add (id::presGain,    "Presence",      { -12.0f, 12.0f, 0.1f }, 0.0f, dbSigned);
    add (id::presFreq,    "Presence Freq", skewed (1000.0f, 8000.0f, 2800.0f), 3500.0f, hz);
    add (id::airGain,     "Air",           { -12.0f, 12.0f, 0.1f }, 0.0f, dbSigned);
    add (id::airFreq,     "Air Freq",      skewed (6000.0f, 20000.0f, 11000.0f), 12000.0f, hz);
    add (id::compThresh,  "Threshold",     { -40.0f, 0.0f, 0.1f }, -12.0f, unit (" dB", 1));
    add (id::compRatio,   "Ratio",         skewed (1.0f, 10.0f, 2.5f), 2.0f, unit (":1", 2));
    add (id::compAttack,  "Attack",        skewed (0.1f, 100.0f, 15.0f), 20.0f, unit (" ms", 1));
    add (id::compRelease, "Release",       skewed (20.0f, 1000.0f, 180.0f), 150.0f, unit (" ms", 0));
    add (id::compMix,     "Glue Mix",      { 0.0f, 100.0f, 0.1f }, 100.0f, unit (" %", 0));
    add (id::width,       "Width",         { 0.0f, 200.0f, 0.1f }, 100.0f, unit (" %", 0));
    add (id::monoBass,    "Mono Bass",     skewed (0.0f, 300.0f, 110.0f), 120.0f,
         [hz] (float v) { return v < 1.0f ? String ("Off") : hz (v); });
    add (id::drive,       "Saturate",      { 0.0f, 100.0f, 0.1f }, 0.0f, unit (" %", 0));
    add (id::limGain,     "Gain",          { 0.0f, 18.0f, 0.01f }, 0.0f, dbSigned);
    add (id::ceiling,     "Ceiling",       { -3.0f, 0.0f, 0.01f }, -0.3f, unit (" dB", 2));
    add (id::limRelease,  "Lim Release",   skewed (10.0f, 500.0f, 80.0f), 80.0f, unit (" ms", 0));
    add (id::target,      "Target",        { -16.0f, -5.0f, 0.1f }, -8.0f, unit (" LUFS", 1));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id::bypass, 1 }, "Bypass", false));

    return { p.begin(), p.end() };
}

// Factory presets: only values that differ from the neutral defaults are listed.
// Index 0 is "Init" so a custom state can report a valid program number while every real preset
// keeps a different one (hosts skip a program change to the number already reported).
struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<Preset>& getPresets()
{
    using namespace id;
    static const std::vector<Preset> presets {
        { "Init",                {} },
        { "Goa Classic '96",     { { lowGain, 1.5f }, { lowFreq, 80.0f }, { lmGain, -1.0f }, { lmFreq, 350.0f }, { presGain, 1.5f }, { presFreq, 3000.0f }, { airGain, 2.0f }, { airFreq, 11000.0f },
                                   { compThresh, -14.0f }, { compRatio, 2.0f }, { compAttack, 25.0f }, { compRelease, 140.0f }, { width, 115.0f }, { monoBass, 110.0f }, { drive, 15.0f }, { limGain, 6.0f }, { target, -9.0f } } },
        { "Modern Goa",          { { lowGain, 2.0f }, { lowFreq, 70.0f }, { lmGain, -1.5f }, { lmFreq, 300.0f }, { presGain, 1.0f }, { presFreq, 3800.0f }, { airGain, 1.5f }, { airFreq, 13000.0f },
                                   { compThresh, -14.0f }, { compRatio, 2.5f }, { compAttack, 20.0f }, { compRelease, 120.0f }, { width, 110.0f }, { monoBass, 130.0f }, { drive, 12.0f }, { limGain, 8.0f }, { target, -8.0f } } },
        { "Full-On Morning",     { { lowGain, 1.5f }, { lowFreq, 80.0f }, { lmGain, -2.0f }, { lmFreq, 280.0f }, { presGain, 2.0f }, { presFreq, 4000.0f }, { airGain, 2.5f }, { airFreq, 12000.0f },
                                   { compThresh, -15.0f }, { compRatio, 2.5f }, { compAttack, 15.0f }, { compRelease, 110.0f }, { width, 120.0f }, { monoBass, 130.0f }, { drive, 18.0f }, { limGain, 9.0f }, { target, -7.0f } } },
        { "Dark Night Psy",      { { lowGain, 2.5f }, { lowFreq, 65.0f }, { lmGain, -1.0f }, { lmFreq, 250.0f }, { presGain, -0.5f }, { presFreq, 3000.0f }, { airGain, 0.5f }, { airFreq, 14000.0f },
                                   { compThresh, -16.0f }, { compRatio, 3.0f }, { compAttack, 15.0f }, { compRelease, 100.0f }, { width, 105.0f }, { monoBass, 140.0f }, { drive, 22.0f }, { limGain, 9.0f }, { target, -7.0f } } },
        { "Acid Lead Shine",     { { lowGain, 1.0f }, { lowFreq, 80.0f }, { lmGain, -1.5f }, { lmFreq, 400.0f }, { presGain, 2.5f }, { presFreq, 2800.0f }, { airGain, 3.0f }, { airFreq, 10000.0f },
                                   { compThresh, -13.0f }, { compRatio, 2.0f }, { compAttack, 30.0f }, { compRelease, 160.0f }, { width, 115.0f }, { drive, 10.0f }, { limGain, 7.0f } } },
        { "Rolling Bass Tight",  { { lowCut, 30.0f }, { lowGain, 1.0f }, { lowFreq, 75.0f }, { lmGain, -2.5f }, { lmFreq, 220.0f },
                                   { compThresh, -16.0f }, { compRatio, 3.0f }, { compAttack, 10.0f }, { compRelease, 90.0f }, { monoBass, 150.0f }, { drive, 15.0f }, { limGain, 8.0f } } },
        { "Psychedelic Wide",    { { presGain, 1.0f }, { presFreq, 4500.0f }, { airGain, 2.0f }, { compThresh, -13.0f }, { width, 140.0f }, { monoBass, 140.0f }, { limGain, 7.0f }, { target, -8.5f } } },
        { "Club Loud",           { { lowGain, 1.5f }, { airGain, 1.5f }, { compThresh, -18.0f }, { compRatio, 3.0f }, { compAttack, 15.0f }, { compRelease, 100.0f },
                                   { drive, 30.0f }, { limGain, 11.0f }, { ceiling, -0.2f }, { limRelease, 60.0f }, { target, -6.0f } } },
        { "Streaming -14 LUFS",  { { compThresh, -12.0f }, { compRatio, 1.8f }, { compAttack, 30.0f }, { compRelease, 200.0f }, { drive, 5.0f },
                                   { limGain, 1.0f }, { ceiling, -1.0f }, { limRelease, 150.0f }, { target, -14.0f } } },
        { "Gentle Glue",         { { compThresh, -10.0f }, { compRatio, 1.5f }, { compAttack, 30.0f }, { compRelease, 250.0f }, { limGain, 4.0f }, { ceiling, -0.5f }, { target, -10.0f } } },
        { "Analog Warmth",       { { lowGain, 1.5f }, { lowFreq, 100.0f }, { lmGain, 0.5f }, { lmFreq, 450.0f }, { presGain, -0.5f }, { airGain, -1.0f }, { airFreq, 14000.0f },
                                   { compThresh, -14.0f }, { compAttack, 25.0f }, { compRelease, 180.0f }, { drive, 35.0f }, { limGain, 6.0f }, { target, -9.0f } } },
        { "Crisp & Airy",        { { lowGain, 0.5f }, { lmGain, -1.0f }, { lmFreq, 300.0f }, { presGain, 1.0f }, { presFreq, 5000.0f }, { airGain, 3.5f }, { airFreq, 14000.0f },
                                   { width, 115.0f }, { drive, 8.0f }, { limGain, 6.0f }, { target, -9.0f } } },
        { "Forest Psy Deep",     { { lowGain, 2.0f }, { lowFreq, 60.0f }, { lmGain, -1.5f }, { lmFreq, 250.0f }, { presGain, -1.0f }, { presFreq, 2500.0f }, { airGain, 1.0f }, { airFreq, 15000.0f },
                                   { compThresh, -16.0f }, { compRatio, 2.5f }, { compAttack, 12.0f }, { compRelease, 100.0f }, { width, 120.0f }, { monoBass, 150.0f }, { drive, 20.0f }, { limGain, 9.0f }, { target, -7.5f } } },
        { "Progressive Goa",     { { lowGain, 1.0f }, { lowFreq, 85.0f }, { lmGain, -1.0f }, { presGain, 0.5f }, { airGain, 1.0f },
                                   { compThresh, -14.0f }, { compAttack, 25.0f }, { compRelease, 200.0f }, { width, 110.0f }, { drive, 10.0f }, { limGain, 6.0f }, { target, -9.0f } } },
        { "Festival Main Stage", { { lowCut, 28.0f }, { lowGain, 2.5f }, { lowFreq, 70.0f }, { lmGain, -2.0f }, { presGain, 1.5f }, { airGain, 2.0f },
                                   { compThresh, -18.0f }, { compRatio, 3.0f }, { compAttack, 12.0f }, { compRelease, 90.0f }, { width, 105.0f }, { monoBass, 160.0f },
                                   { drive, 28.0f }, { limGain, 11.0f }, { ceiling, -0.2f }, { limRelease, 50.0f }, { target, -6.0f } } },
        { "Psybient / Chill",    { { lowGain, 1.0f }, { lowFreq, 80.0f }, { airGain, 1.5f }, { compThresh, -10.0f }, { compRatio, 1.5f }, { compAttack, 40.0f }, { compRelease, 300.0f },
                                   { width, 130.0f }, { monoBass, 100.0f }, { drive, 5.0f }, { limGain, 3.0f }, { ceiling, -1.0f }, { limRelease, 200.0f }, { target, -12.0f } } },
        { "Vintage Tape Goa",    { { lowGain, 2.0f }, { lowFreq, 90.0f }, { presGain, 0.5f }, { presFreq, 2500.0f }, { airGain, -1.5f }, { airFreq, 16000.0f },
                                   { compThresh, -14.0f }, { compAttack, 30.0f }, { compRelease, 200.0f }, { width, 95.0f }, { drive, 45.0f }, { limGain, 6.0f }, { target, -9.0f } } },
        { "Punchy Kick Focus",   { { lowGain, 1.5f }, { lowFreq, 60.0f }, { lmGain, -2.0f }, { lmFreq, 350.0f }, { compThresh, -14.0f }, { compRatio, 2.5f }, { compAttack, 35.0f }, { compRelease, 80.0f },
                                   { monoBass, 130.0f }, { drive, 12.0f }, { limGain, 7.0f }, { limRelease, 40.0f } } },
        { "Transparent Master",  { { compThresh, -8.0f }, { compRatio, 1.3f }, { compAttack, 30.0f }, { compRelease, 250.0f }, { monoBass, 0.0f },
                                   { limGain, 3.0f }, { ceiling, -1.0f }, { limRelease, 120.0f }, { target, -10.0f } } },
        { "Mono-Safe Club",      { { lowCut, 25.0f }, { lowGain, 1.5f }, { compThresh, -15.0f }, { compRatio, 2.5f }, { width, 90.0f }, { monoBass, 200.0f },
                                   { drive, 15.0f }, { limGain, 8.0f }, { target, -7.5f } } },
    };
    return presets;
}
} // namespace gm
