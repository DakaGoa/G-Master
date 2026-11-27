#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace gm
{
//==============================================================================
void GMasterProcessor::MonoFifo::push (const float* l, const float* r, int n)
{
    auto w = fifo.write (n);   // silently drops what doesn't fit if the reader is behind
    for (int i = 0; i < w.blockSize1; ++i) data[(size_t) (w.startIndex1 + i)] = 0.5f * (l[i] + r[i]);
    for (int i = 0; i < w.blockSize2; ++i) data[(size_t) (w.startIndex2 + i)] = 0.5f * (l[w.blockSize1 + i] + r[w.blockSize1 + i]);
}

template <typename OnFrame>
void GMasterProcessor::Spectrum::feed (MonoFifo& src, OnFrame&& onFrame)
{
    constexpr int hop = fftSize / 4;
    auto rd = src.fifo.read (src.fifo.getNumReady());
    auto consume = [&] (int start, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            history[(size_t) writePos] = src.data[(size_t) (start + i)];
            writePos = (writePos + 1) % fftSize;
            if (++fresh < hop) continue;
            fresh = 0;

            double sq = 0;
            for (int k = 0; k < fftSize; ++k)
            {
                const float v = history[(size_t) ((writePos + k) % fftSize)];
                work[(size_t) k] = v;
                sq += (double) v * v;
            }
            frameRms = (float) std::sqrt (sq / fftSize);
            std::fill (work.begin() + fftSize, work.end(), 0.0f);
            window.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
            fft.performFrequencyOnlyForwardTransform (work.data(), true);
            const float norm = 4.0f / (float) fftSize;   // full-scale sine -> 0 dB with a Hann window
            for (int b = 0; b < numBins; ++b) { const float m = work[(size_t) b] * norm; power[(size_t) b] = m * m; }
            onFrame();
        }
    };
    consume (rd.startIndex1, rd.blockSize1);
    consume (rd.startIndex2, rd.blockSize2);
}

//==============================================================================
GMasterProcessor::GMasterProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GMASTER", createLayout())
{
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);   // 4x, linear phase
    startTimerHz (30);
}

GMasterProcessor::~GMasterProcessor() { stopTimer(); }

bool GMasterProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void GMasterProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    rate = sampleRate;
    maxChunk = juce::jmax (16, samplesPerBlock);

    oversampler->initProcessing ((size_t) maxChunk);
    oversampler->reset();
    const double osRate = sampleRate * (double) oversampler->getOversamplingFactor();

    // limiter lookahead: 1.5 ms, L = 4m+1 at the 4x rate so its L-1 delay is exactly m base samples
    const int m = juce::jmax (1, (int) std::lround (0.0015 * sampleRate));
    limiter.prepare (4 * m + 1);
    latency = (int) std::lround (oversampler->getLatencyInSamples()) + m;
    setLatencySamples (latency);

    for (int ch = 0; ch < 2; ++ch)
    {
        dryRing[ch].assign ((size_t) latency + 1, 0.0f);
        dryTmp[ch].assign ((size_t) maxChunk, 0.0f);
        for (auto& f : eq[ch]) f.reset();
        lowMFilt[ch] = { BiquadCoeffs::make (BT::lowPass, sampleRate, 150.0, 0.7071) };
        lowSFilt[ch] = lowMFilt[ch];
    }
    dryPos = 0;
    eqCache.fill (-1.0e9f);
    sideHpFreq = -1.0f;

    comp.prepare (sampleRate);
    inLoud.prepare (sampleRate);
    outLoud.prepare (sampleRate);
    kickBass.prepare (sampleRate);

    inGainSm.reset (sampleRate, 0.05);   inGainSm.setCurrentAndTargetValue (dbToGain (param (id::input)));
    widthSm.reset (sampleRate, 0.05);    widthSm.setCurrentAndTargetValue (param (id::width) * 0.01f);
    bypassSm.reset (sampleRate, 0.02);   bypassSm.setCurrentAndTargetValue (param (id::bypass) > 0.5f ? 1.0f : 0.0f);
    limGainSm.reset (osRate, 0.05);      limGainSm.setCurrentAndTargetValue (dbToGain (param (id::limGain)));
    driveSm.reset (osRate, 0.05);        driveSm.setCurrentAndTargetValue (param (id::drive) * 0.01f);
    corrLR = corrLL = corrRR = 0;
}

std::array<BiquadCoeffs, 6> GMasterProcessor::makeEq (double sr) const
{
    const float lowCut = param (id::lowCut);
    return { BiquadCoeffs::make (BT::highPass, sr, lowCut, 0.5412),          // 4th-order Butterworth low cut
             BiquadCoeffs::make (BT::highPass, sr, lowCut, 1.3066),
             BiquadCoeffs::make (BT::lowShelf, sr, param (id::lowFreq), 0.707, param (id::lowGain)),
             BiquadCoeffs::make (BT::peak, sr, param (id::lmFreq), 0.8, param (id::lmGain)),
             BiquadCoeffs::make (BT::peak, sr, param (id::presFreq), 0.7, param (id::presGain)),
             BiquadCoeffs::make (BT::highShelf, sr, param (id::airFreq), 0.6, param (id::airGain)) };
}

//==============================================================================
void GMasterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2) return;

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    for (int start = 0, n = buffer.getNumSamples(); start < n; start += maxChunk)
        processChunk (L + start, R + start, juce::jmin (maxChunk, n - start));
}

void GMasterProcessor::processChunk (float* L, float* R, int n)
{
    const double sr = rate.load();
    const double osRate = sr * (double) oversampler->getOversamplingFactor();

    for (int i = 0; i < n; ++i) { dryTmp[0][(size_t) i] = L[i]; dryTmp[1][(size_t) i] = R[i]; }

    // ---- input gain + input analysis
    inGainSm.setTargetValue (dbToGain (param (id::input)));
    float pk[2] = { 0, 0 };
    for (int i = 0; i < n; ++i)
    {
        const float g = inGainSm.getNextValue();
        L[i] *= g; R[i] *= g;
        pk[0] = std::max (pk[0], std::abs (L[i]));
        pk[1] = std::max (pk[1], std::abs (R[i]));
    }
    inPeak[0] = gainToDb (pk[0]); inPeak[1] = gainToDb (pk[1]);
    inLoud.process (L, R, n);
    kickBass.process (L, R, n);
    fifoIn.push (L, R, n);

    const bool learn = learning.load();
    if (learn)
    {
        double ll = 0, rr = 0, lr = 0, lm = 0, ls = 0;
        for (int i = 0; i < n; ++i)
        {
            ll += (double) L[i] * L[i]; rr += (double) R[i] * R[i]; lr += (double) L[i] * R[i];
            const double mm = lowMFilt[1].process (lowMFilt[0].process (0.5 * (L[i] + R[i])));
            const double ss = lowSFilt[1].process (lowSFilt[0].process (0.5 * (L[i] - R[i])));
            lm += mm * mm; ls += ss * ss;
        }
        if (std::sqrt ((ll + rr) / (2.0 * n)) > 0.003)   // > -50 dBFS: only count real music
        {
            learnSeconds = learnSeconds.load() + n / sr;
            learnPeak = std::max (learnPeak.load(), (double) std::max (pk[0], pk[1]));
            learnLL = learnLL.load() + ll; learnRR = learnRR.load() + rr; learnLR = learnLR.load() + lr;
            learnLowM = learnLowM.load() + lm; learnLowS = learnLowS.load() + ls;
        }
    }

    // ---- tone EQ (coefficients only rebuilt when a control moved)
    const std::array<float, 10> eqNow { param (id::lowCut), param (id::lowGain), param (id::lowFreq), param (id::lmGain), param (id::lmFreq),
                                        param (id::presGain), param (id::presFreq), param (id::airGain), param (id::airFreq), (float) sr };
    if (eqNow != eqCache)
    {
        eqCache = eqNow;
        const auto c = makeEq (sr);
        for (int ch = 0; ch < 2; ++ch)
            for (size_t k = 0; k < c.size(); ++k) eq[ch][k].c = c[k];
    }
    for (int i = 0; i < n; ++i)
    {
        double l = L[i], r = R[i];
        for (int k = 0; k < 6; ++k) { l = eq[0][k].process (l); r = eq[1][k].process (r); }
        L[i] = (float) l; R[i] = (float) r;
    }

    // ---- glue compressor
    comp.setParams (param (id::compThresh), param (id::compRatio), param (id::compAttack), param (id::compRelease));
    compGR = comp.process (L, R, n, param (id::compMix) * 0.01f, learn ? detHist.data() : nullptr);

    // ---- stereo: mono-maker below the crossover, width above it
    const float mono = param (id::monoBass);
    if (std::abs (mono - sideHpFreq) > 0.5f)
    {
        sideHpFreq = mono;
        const auto c = BiquadCoeffs::make (BT::highPass, sr, juce::jmax (1.0f, mono), 0.7071);   // LR4 high side
        sideHp[0].c = c; sideHp[1].c = c;
    }
    widthSm.setTargetValue (param (id::width) * 0.01f);
    for (int i = 0; i < n; ++i)
    {
        const double mid = 0.5 * (L[i] + R[i]);
        double side = 0.5 * (L[i] - R[i]);
        if (mono >= 1.0f) side = sideHp[1].process (sideHp[0].process (side));
        side *= widthSm.getNextValue();
        L[i] = (float) (mid + side); R[i] = (float) (mid - side);
    }

    // ---- 4x oversampled: limiter drive -> soft saturation -> brickwall limiter
    float* chans[2] = { L, R };
    juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
    auto up = oversampler->processSamplesUp (block);
    auto* uL = up.getChannelPointer (0);
    auto* uR = up.getChannelPointer (1);
    const int un = (int) up.getNumSamples();
    const float ceil = dbToGain (param (id::ceiling));

    limGainSm.setTargetValue (dbToGain (param (id::limGain)));
    driveSm.setTargetValue (param (id::drive) * 0.01f);
    for (int i = 0; i < un; ++i)
    {
        const float g = limGainSm.getNextValue(), d = driveSm.getNextValue();
        float l = uL[i] * g, r = uR[i] * g;
        if (d > 0.0f)
        {
            l += d * (ceil * std::tanh (l / ceil) - l);
            r += d * (ceil * std::tanh (r / ceil) - r);
        }
        uL[i] = l; uR[i] = r;
    }
    limiter.setParams (ceil, param (id::limRelease), osRate);
    limGR = -gainToDb (limiter.process (uL, uR, un));
    oversampler->processSamplesDown (block);

    // ---- safety clip (downsampling filter overshoot), latency-matched bypass, output metering
    bypassSm.setTargetValue (param (id::bypass) > 0.5f ? 1.0f : 0.0f);
    const int ring = (int) dryRing[0].size();
    float opk[2] = { 0, 0 };
    double lr = 0, ll = 0, rr = 0;
    for (int i = 0; i < n; ++i)
    {
        dryRing[0][(size_t) dryPos] = dryTmp[0][(size_t) i];
        dryRing[1][(size_t) dryPos] = dryTmp[1][(size_t) i];
        dryPos = (dryPos + 1) % ring;
        const float b = bypassSm.getNextValue();
        L[i] = juce::jlimit (-ceil, ceil, L[i]) * (1.0f - b) + dryRing[0][(size_t) dryPos] * b;
        R[i] = juce::jlimit (-ceil, ceil, R[i]) * (1.0f - b) + dryRing[1][(size_t) dryPos] * b;
        opk[0] = std::max (opk[0], std::abs (L[i]));
        opk[1] = std::max (opk[1], std::abs (R[i]));
        lr += (double) L[i] * R[i]; ll += (double) L[i] * L[i]; rr += (double) R[i] * R[i];
    }
    outPeak[0] = gainToDb (opk[0]); outPeak[1] = gainToDb (opk[1]);
    truePeakHold = std::max (truePeakHold.load(), std::max (outPeak[0].load(), outPeak[1].load()));
    corrLR = 0.9 * corrLR + lr; corrLL = 0.9 * corrLL + ll; corrRR = 0.9 * corrRR + rr;
    if (corrLL * corrRR > 1e-12) correlation = (float) (corrLR / std::sqrt (corrLL * corrRR));
    outLoud.process (L, R, n);
    fifoOut.push (L, R, n);
}

//==============================================================================
void GMasterProcessor::analysisTick()
{
    const bool listening = autoState == AutoState::listening;
    auto smooth = [] (std::vector<float>& disp, const std::vector<float>& pw)
    {
        for (size_t b = 0; b < disp.size(); ++b)
        {
            const float db = powToDb (pw[b], -120.0f);
            disp[b] += (db - disp[b]) * (db > disp[b] ? 0.6f : 0.12f);
        }
    };
    anaIn.feed (fifoIn, [&]
    {
        smooth (specIn, anaIn.power);
        if (listening && anaIn.frameRms > 0.001f)
        {
            for (int b = 0; b < numBins; ++b) learnPow[(size_t) b] += anaIn.power[(size_t) b];
            ++learnFrames;
        }
    });
    anaOut.feed (fifoOut, [&] { smooth (specOut, anaOut.power); });

    if (autoState == AutoState::listening)
    {
        constexpr double listenSeconds = 10.0;
        autoProgress = (float) juce::jlimit (0.0, 1.0, learnSeconds.load() / listenSeconds) * 0.6f;
        autoStatus = "Listening to the mix... " + juce::String (juce::roundToInt (autoProgress / 0.6f * 100.0f)) + "%";
        if (learnSeconds.load() >= listenSeconds && learnFrames > 20)
        {
            learning = false;
            computeAutoSettings();
            matchIter = 0;
            matchResetGen = outLoud.accResets.load() + 1;
            outLoud.requestAccumReset();
            autoState = AutoState::matching;
        }
    }
    else if (autoState == AutoState::matching)
    {
        if (param (id::bypass) > 0.5f)   // the output meter hears the dry mix while bypassed, so hold
        {
            matchResetGen = outLoud.accResets.load() + 1;
            outLoud.requestAccumReset();
            autoStatus = "Paused - turn BYPASS off to finish matching loudness";
            return;
        }
        constexpr int blocksNeeded = 20;   // ~2 s of gated momentary blocks after each gain move
        const int blocks = outLoud.accResets.load() >= matchResetGen ? outLoud.accBlocks.load() : 0;
        autoProgress = 0.6f + 0.4f * juce::jlimit (0.0f, 1.0f, ((float) matchIter + (float) blocks / blocksNeeded) / 4.0f);
        autoStatus = "Matching loudness to " + juce::String (param (id::target), 1) + " LUFS...";
        if (blocks >= blocksNeeded)
        {
            const float measured = LoudnessMeter::toLufs (outLoud.accEnergy.load() / blocks);
            const float delta = param (id::target) - measured;
            const float gain = param (id::limGain);
            const bool atLimit = (delta > 0 && gain >= 17.99f && param (id::drive) >= 59.9f) || (delta < 0 && gain <= 0.01f);
            if (std::abs (delta) < 0.3f || matchIter >= 8 || atLimit)
            {
                autoState = AutoState::done;
                autoProgress = 1.0f;
                autoStatus = "Done: " + juce::String (measured, 1) + " LUFS (gain +" + juce::String (gain, 1) + " dB)"
                           + (atLimit && delta > 0.3f ? " - target not reachable within 18 dB" : juce::String()) + "  |  " + autoSummary;
            }
            else
            {
                const float newGain = juce::jlimit (0.0f, 18.0f, gain + delta);
                setParam (id::limGain, newGain);
                setParam (id::drive, autoDriveFor (newGain));
                ++matchIter;
                matchResetGen = outLoud.accResets.load() + 1;
                outLoud.requestAccumReset();
            }
        }
    }
}

void GMasterProcessor::startAuto()
{
    if (rate.load() <= 0) return;
    learning = false;   // audio thread stops accumulating, so the reset below is race-free
    learnSeconds = 0; learnPeak = 0; learnLL = 0; learnRR = 0; learnLR = 0; learnLowM = 0; learnLowS = 0;
    for (auto& h : detHist) h.store (0);
    std::fill (learnPow.begin(), learnPow.end(), 0.0);
    learnFrames = 0;
    inLoud.requestIntegratedReset();
    autoState = AutoState::listening;
    autoProgress = 0;
    autoStatus = "Listening... play the busiest part (the drop) of your track";
    learning = true;
}

void GMasterProcessor::cancelAuto()
{
    learning = false;
    autoState = AutoState::idle;
    autoProgress = 0;
    autoStatus = "Auto master cancelled";
}

void GMasterProcessor::computeAutoSettings()
{
    const double sr = rate.load(), binHz = sr / fftSize;

    // ---- tonal balance vs. a Goa reference curve (per-octave energy relative to the bass band).
    // Built from the "balanced mix = -4.5 dB/oct PSD" rule of thumb (~-1.5 dB/oct per octave band),
    // with a slight low-mid scoop and brighter 2-6 kHz for psychedelic leads.
    struct Band { double lo, hi; float target; };
    const std::array<Band, 6> bands { { { 30, 60, -1.0f }, { 60, 150, 0.0f }, { 150, 500, -3.5f },
                                        { 500, 2000, -5.0f }, { 2000, 6000, -7.0f }, { 6000, 16000, -12.0f } } };
    auto bandEnergy = [&] (double lo, double hi)
    {
        double e = 0;
        for (int b = juce::jmax (1, (int) std::ceil (lo / binHz)); b < juce::jmin (numBins, (int) std::ceil (hi / binHz)); ++b)
            e += learnPow[(size_t) b];
        return e / juce::jmax (1, learnFrames);
    };
    std::array<float, 6> shape {}, delta {};
    float meanShape = 0, meanTarget = 0;
    for (size_t i = 0; i < bands.size(); ++i)
    {
        shape[i] = powToDb (bandEnergy (bands[i].lo, bands[i].hi) / std::log2 (bands[i].hi / bands[i].lo));
        meanShape += shape[i] / 6.0f;
        meanTarget += bands[i].target / 6.0f;
    }
    for (size_t i = 0; i < bands.size(); ++i) delta[i] = (bands[i].target - meanTarget) - (shape[i] - meanShape);

    const auto kb = kickBass.report();
    const bool fighting = kb.valid && kb.verdict == 2;

    constexpr float amount = 0.6f;   // correct only part of the gap: mastering EQ should stay gentle
    float lowGain = juce::jlimit (-4.0f, 4.0f, amount * 0.5f * (delta[0] + delta[1]));
    if (fighting) lowGain = juce::jmin (lowGain, 0.0f);   // boosting lows makes a kick/bass clash worse
    const float lmGain = juce::jlimit (-4.0f, 4.0f, amount * delta[2]);
    const float presGain = juce::jlimit (-4.0f, 4.0f, amount * delta[4]);
    const float airGain = juce::jlimit (-4.5f, 4.5f, amount * delta[5]);
    const float infraDb = powToDb (bandEnergy (10, 28) / juce::jmax (1e-20, bandEnergy (30, 60)), -60.0f);
    const float lowCut = infraDb > -12.0f ? 30.0f : (infraDb > -20.0f ? 25.0f : 20.0f);

    // ---- dynamics: threshold from the compressor detector's own level distribution
    const float inLufs = inLoud.integrated.load();
    const float peakDb = gainToDb ((float) learnPeak.load());
    const float plr = peakDb - inLufs;
    const double pct = plr > 14 ? 0.70 : (plr > 10 ? 0.80 : 0.90);
    long long total = 0;
    for (auto& h : detHist) total += h.load();
    float thr = -12.0f;
    long long run = 0;
    for (int b = 0; b < GlueCompressor::histBins && total > 0; ++b)
    {
        run += detHist[(size_t) b].load();
        if (run >= (long long) (pct * (double) total)) { thr = -80.0f + 0.5f * (float) b; break; }
    }
    thr = juce::jlimit (-40.0f, 0.0f, thr);
    const float ratio = plr > 14 ? 2.5f : (plr > 10 ? 2.0f : 1.5f);
    const float bpm = kickBass.bpm.load();   // tempo heard in the kicks; the DAW tempo is often left at 120
    const float release = juce::jlimit (60.0f, 250.0f, 60000.0f / bpm / 4.0f);   // one 16th note
    const float attack = plr > 12 ? 15.0f : 25.0f;
    const float drive = plr > 14 ? 20.0f : (plr > 10 ? 12.0f : 5.0f);

    // ---- stereo image
    const float lowSideDb = powToDb (learnLowS.load() / juce::jmax (1e-20, learnLowM.load()), -60.0f);
    const float monoFreq = lowSideDb > -10.0f ? 160.0f : (lowSideDb > -16.0f ? 130.0f : 110.0f);
    const double denom = std::sqrt (learnLL.load() * learnRR.load());
    const float corr = denom > 0 ? (float) (learnLR.load() / denom) : 1.0f;
    const float width = corr > 0.9f ? 125.0f : (corr > 0.7f ? 112.0f : (corr > 0.4f ? 102.0f : 90.0f));

    // ---- loudness: first guess, refined in the matching phase
    const float limGain = juce::jlimit (0.0f, 18.0f, param (id::target) - inLufs + 1.0f);

    setParam (id::lowCut, lowCut);
    setParam (id::lowGain, lowGain);   setParam (id::lowFreq, 80.0f);
    setParam (id::lmGain, lmGain);     setParam (id::lmFreq, 320.0f);
    setParam (id::presGain, presGain); setParam (id::presFreq, 3500.0f);
    setParam (id::airGain, airGain);   setParam (id::airFreq, 12000.0f);
    setParam (id::compThresh, thr);    setParam (id::compRatio, ratio);
    setParam (id::compAttack, attack); setParam (id::compRelease, release); setParam (id::compMix, 100.0f);
    setParam (id::width, width);       setParam (id::monoBass, monoFreq);
    setParam (id::limRelease, plr > 12 ? 60.0f : 90.0f);
    autoPeakDb = peakDb;
    autoBaseDrive = drive;
    setParam (id::limGain, limGain);
    setParam (id::drive, autoDriveFor (limGain));
    currentProgram = -1;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));

    auto sgn = [] (float v) { return (v >= 0 ? "+" : "") + juce::String (v, 1); };
    autoSummary = "in " + juce::String (inLufs, 1) + " LUFS, PLR " + juce::String (plr, 1) + " dB, "
                + juce::String (juce::roundToInt (bpm)) + " BPM | EQ L" + sgn (lowGain) + " LM" + sgn (lmGain)
                + " P" + sgn (presGain) + " A" + sgn (airGain) + " | mono " + juce::String (juce::roundToInt (monoFreq))
                + " Hz, width " + juce::String (juce::roundToInt (width)) + "%"
                + (kb.valid ? " | " + kb.headline : juce::String());
}

// Beyond ~3 dB of peak limiting, soft-clip the (kick) peaks instead of ducking the whole mix:
// +8% saturation per extra dB the limiter would have to remove.
float GMasterProcessor::autoDriveFor (float limGainDb) const
{
    const float limiting = limGainDb - (param (id::ceiling) - autoPeakDb);
    return juce::jlimit (autoBaseDrive, 60.0f, autoBaseDrive + juce::jmax (0.0f, limiting - 3.0f) * 8.0f);
}

void GMasterProcessor::setParam (const char* pid, float value)
{
    if (auto* p = apvts.getParameter (pid))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

//==============================================================================
void GMasterProcessor::setCurrentProgram (int index)
{
    const auto& presets = getPresets();
    if (! juce::isPositiveAndBelow (index, (int) presets.size())) return;

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p); rp != nullptr && rp->getParameterID() != id::bypass)
        {
            float v = rp->getDefaultValue();
            for (auto& [pid, value] : presets[(size_t) index].values)
                if (rp->getParameterID() == pid) v = rp->convertTo0to1 (value);
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (v);
            rp->endChangeGesture();
        }
    currentProgram = index;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

const juce::String GMasterProcessor::getProgramName (int index)
{
    const auto& presets = getPresets();
    return juce::isPositiveAndBelow (index, (int) presets.size()) ? juce::String (presets[(size_t) index].name) : juce::String();
}

void GMasterProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void GMasterProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", 0);
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* GMasterProcessor::createEditor() { return new GMasterEditor (*this); }
} // namespace gm

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new gm::GMasterProcessor(); }
