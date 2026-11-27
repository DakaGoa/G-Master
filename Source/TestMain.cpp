// Offline self-test: runs the plugin with no host on a synthetic Goa mix and asserts the DSP contracts,
// then snapshots the editor to PNG.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iostream>

using namespace gm;

// Four-on-the-floor kick (145 BPM unless set), rolling off-beat bass (16ths 2-4), detuned stereo saw lead, hats.
// clash=true makes the bass play every 16th with full-length notes on the kick's pitch.
struct GoaSynth
{
    double sr;
    bool clash = false;
    double bpm = 145.0;
    long long t = 0;
    juce::Random rng { 7 };
    double kickPhase = 0, bassPhase = 0, leadA = 0, leadB = 0, bassLp = 0, hatHp = 0, hatPrev = 0;

    void render (float* l, float* r, int n)
    {
        const double beat = 60.0 / bpm * sr, six = beat / 4.0;
        for (int i = 0; i < n; ++i, ++t)
        {
            const double inBeat = std::fmod ((double) t, beat), sec = inBeat / sr;
            // kick: pitch drop 160 -> 50 Hz, ~110 ms body
            const double kf = 50.0 + 110.0 * std::exp (-sec / 0.025);
            kickPhase += kf / sr;
            const double kick = inBeat < 0.12 * sr ? 0.55 * std::sin (juce::MathConstants<double>::twoPi * kickPhase) * std::exp (-sec / 0.07) : 0.0;
            if (inBeat < 1.0) kickPhase = 0;

            // bass: saw through a one-pole low-pass, gated notes
            const int step = (int) (inBeat / six);
            const double inStep = std::fmod (inBeat, six);
            const bool noteOn = clash ? true : (step > 0 && inStep < 0.7 * six);
            const double bf = clash ? 50.0 : 55.0 * (step == 3 ? 1.5 : 1.0);
            bassPhase += bf / sr;
            const double saw = 2.0 * (bassPhase - std::floor (bassPhase)) - 1.0;
            bassLp += 0.04 * (saw - bassLp);
            const double benv = noteOn ? (clash ? 1.0 : std::exp (-inStep / sr / 0.08)) : 0.0;
            const double bass = 0.42 * bassLp * benv;

            // lead: two detuned saws, one per side
            const double lf = 440.0 * std::pow (2.0, (double) ((t / (long long) six) % 4) * 3.0 / 12.0);
            leadA += lf / sr; leadB += lf * 1.006 / sr;
            const double la = 2.0 * (leadA - std::floor (leadA)) - 1.0, lb = 2.0 * (leadB - std::floor (leadB)) - 1.0;

            // hats: high-passed noise on the off-beat 8th
            const double noise = rng.nextDouble() * 2.0 - 1.0;
            hatHp = noise - hatPrev; hatPrev = noise;
            const double hEnv = std::fmod (inBeat + beat / 2.0, beat) < 0.03 * sr ? std::exp (-std::fmod (inBeat + beat / 2.0, beat) / sr / 0.01) : 0.0;
            const double hat = 0.05 * hatHp * hEnv;

            const double mono = kick + bass;
            l[i] = (float) (mono + 0.06 * la + 0.02 * lb + hat);
            r[i] = (float) (mono + 0.02 * la + 0.06 * lb + 0.7 * hat);
        }
    }
};

struct Stats { float peakDb = -200; bool finite = true; };

static Stats run (GMasterProcessor& p, GoaSynth& s, double seconds, bool tick, std::vector<float>* capIn = nullptr, std::vector<float>* capOut = nullptr)
{
    constexpr int bs = 512;
    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
    Stats st;
    for (int pos = 0; pos < (int) (seconds * s.sr); pos += bs)
    {
        s.render (buf.getWritePointer (0), buf.getWritePointer (1), bs);
        if (capIn) capIn->insert (capIn->end(), buf.getReadPointer (0), buf.getReadPointer (0) + bs);
        p.processBlock (buf, midi);
        if (capOut) capOut->insert (capOut->end(), buf.getReadPointer (0), buf.getReadPointer (0) + bs);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < bs; ++i)
            {
                const float v = buf.getSample (ch, i);
                if (! std::isfinite (v)) st.finite = false;
                st.peakDb = std::max (st.peakDb, gainToDb (std::abs (v), -200.0f));
            }
        if (tick) p.analysisTick();
    }
    return st;
}

static void setP (GMasterProcessor& p, const char* pid, float v)
{
    auto* prm = p.apvts.getParameter (pid);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    constexpr double sr = 48000.0;
    int fails = 0;
    auto check = [&] (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "PASS  " : "FAIL  ") << what << std::endl;
        if (! ok) ++fails;
    };
    auto make = [] { auto p = std::make_unique<GMasterProcessor>(); p->setPlayConfigDetails (2, 2, sr, 512); p->prepareToPlay (sr, 512); return p; };

    // 1) every factory preset stays under its ceiling and produces finite audio
    for (int i = 0; i < (int) getPresets().size(); ++i)
    {
        auto p = make();
        p->setCurrentProgram (i);
        GoaSynth s { sr };
        const auto st = run (*p, s, 4.0, false);
        const float ceil = p->apvts.getRawParameterValue (id::ceiling)->load();
        check (st.finite && st.peakDb <= ceil + 0.01f,
               "preset " + juce::String (i + 1) + " '" + p->getProgramName (i) + "' peak " + juce::String (st.peakDb, 2) + " dB <= ceiling " + juce::String (ceil, 2));
    }

    // 2) limiter stress: +18 dB into a -1 dB ceiling with full saturation
    {
        auto p = make();
        setP (*p, id::limGain, 18.0f); setP (*p, id::ceiling, -1.0f); setP (*p, id::drive, 100.0f);
        GoaSynth s { sr };
        const auto st = run (*p, s, 4.0, false);
        check (st.finite && st.peakDb <= -0.99f, "limiter stress peak " + juce::String (st.peakDb, 3) + " dB <= -1 dB");
    }

    // 3) bypass is latency-compensated and bit-transparent
    {
        auto p = make();
        setP (*p, id::bypass, 1.0f);
        p->prepareToPlay (sr, 512);   // start fully bypassed
        GoaSynth s { sr };
        std::vector<float> in, out;
        run (*p, s, 1.0, false, &in, &out);
        const int lat = p->getLatencySamples();
        float err = 0;
        for (size_t i = (size_t) lat; i < out.size(); ++i) err = std::max (err, std::abs (out[i] - in[i - (size_t) lat]));
        check (lat > 0 && err < 1e-6f, "bypass null test: latency " + juce::String (lat) + " samples, max error " + juce::String (err, 8));
    }

    // 4) kick/bass check at 138 BPM (not the 145 default): tempo comes from the kicks, clean vs. clashing groove
    {
        auto clean = make();
        GoaSynth s { sr };
        s.bpm = 138.0;
        run (*clean, s, 12.0, false);
        const auto rc = clean->kickBass.report();
        std::cout << "      clean: " << rc.headline << " | duck " << rc.duckDb << " dB, kick/bass " << rc.kickOverBassDb
                  << " dB, overlap " << rc.overlapPct << "% (" << rc.kickHz << "/" << rc.bassHz << " Hz), kicks " << clean->kickBass.kicks.load() << std::endl;
        check (rc.valid && rc.verdict < 2, "kick/bass check: clean groove not flagged as fighting");
        check (std::abs (clean->kickBass.bpm.load() - 138.0f) < 2.0f, "kick/bass check: tempo measured from kicks " + juce::String (clean->kickBass.bpm.load(), 1) + " BPM (track 138)");

        auto clash = make();
        GoaSynth s2 { sr };
        s2.clash = true;
        s2.bpm = 138.0;
        run (*clash, s2, 12.0, false);
        const auto rx = clash->kickBass.report();
        std::cout << "      clash: " << rx.headline << " | duck " << rx.duckDb << " dB, kick/bass " << rx.kickOverBassDb
                  << " dB, overlap " << rx.overlapPct << "% (" << rx.kickHz << "/" << rx.bassHz << " Hz), kicks " << clash->kickBass.kicks.load() << std::endl;
        check (rx.valid && rx.verdict == 2, "kick/bass check: clashing groove flagged as fighting");
    }

    // 5) auto master: holds while bypassed, then converges to the loudness target
    std::unique_ptr<GMasterProcessor> autoProc;
    {
        autoProc = make();
        check (autoProc->getCurrentProgram() == 0 && autoProc->getProgramName (0) == "Init" && autoProc->getNumPrograms() == 21,
               "fresh instance reports program 0 'Init', so host can pick each of the 20 presets");
        setP (*autoProc, id::target, -8.0f);
        setP (*autoProc, id::bypass, 1.0f);
        autoProc->startAuto();
        GoaSynth s { sr };
        double t = 0;
        while (t < 30.0 && autoProc->getAutoState() == GMasterProcessor::AutoState::listening) { run (*autoProc, s, 1.0, true); t += 1.0; }
        const float guess = autoProc->apvts.getRawParameterValue (id::limGain)->load();
        run (*autoProc, s, 6.0, true); t += 6.0;
        check (autoProc->getAutoState() == GMasterProcessor::AutoState::matching && autoProc->getAutoStatus().contains ("Paused")
                   && autoProc->apvts.getRawParameterValue (id::limGain)->load() == guess,
               "auto master holds gain at " + juce::String (guess, 1) + " dB while bypassed");
        setP (*autoProc, id::bypass, 0.0f);
        while (t < 90.0 && autoProc->getAutoState() != GMasterProcessor::AutoState::done) { run (*autoProc, s, 1.0, true); t += 1.0; }
        check (autoProc->getAutoState() == GMasterProcessor::AutoState::done, "auto master finished in " + juce::String (t, 0) + " s");
        std::cout << "      " << autoProc->getAutoStatus() << std::endl;
        check (autoProc->getSelectedPreset() == -1 && autoProc->getCurrentProgram() == 0, "after auto master the state is custom and reported to the host as Init");
        autoProc->outLoud.requestIntegratedReset();
        const auto st = run (*autoProc, s, 10.0, true);
        const float integ = autoProc->outLoud.integrated.load();
        check (std::abs (integ - (-8.0f)) < 1.0f && st.peakDb <= autoProc->apvts.getRawParameterValue (id::ceiling)->load() + 0.01f,
               "auto master output " + juce::String (integ, 2) + " LUFS (target -8), peak " + juce::String (st.peakDb, 2) + " dB");
    }

    // 6) UI snapshots (spectrum and kick/bass tabs)
    {
        GoaSynth s { sr };
        run (*autoProc, s, 2.0, true);
        std::unique_ptr<juce::AudioProcessorEditor> ed (autoProc->createEditor());
        auto* gme = dynamic_cast<GMasterEditor*> (ed.get());
        ed->setVisible (true);
        juce::PNGImageFormat png;
        for (int tab = 0; tab < 2; ++tab)
        {
            gme->showKickBass (tab == 1);
            for (int i = 0; i < 40; ++i) gme->poll();
            auto shot = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto file = juce::File::getCurrentWorkingDirectory().getChildFile (tab == 0 ? "gmaster_ui.png" : "gmaster_ui_kickbass.png");
            file.deleteFile();
            juce::FileOutputStream os (file);
            check (os.openedOk() && png.writeImageToStream (shot, os), "UI snapshot -> " + file.getFullPathName());
        }
    }

    std::cout << (fails == 0 ? "ALL PASSED" : juce::String (fails) + " FAILED") << std::endl;
    return fails == 0 ? 0 : 1;
}
