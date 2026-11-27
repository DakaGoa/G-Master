#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>

namespace gm
{
inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floor = -120.0f) noexcept { return g > 0.0f ? std::max (floor, 20.0f * std::log10 (g)) : floor; }
inline float powToDb (double p, float floor = -120.0f) noexcept { return p > 0.0 ? std::max (floor, (float) (10.0 * std::log10 (p))) : floor; }

//==============================================================================
// RBJ-cookbook biquad, double precision (float biquads are too noisy at 20-60 Hz).
struct BiquadCoeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    enum class Type { lowPass, highPass, bandPass, peak, lowShelf, highShelf };

    static BiquadCoeffs make (Type t, double sr, double f, double q, double gainDb = 0.0)
    {
        f = juce::jlimit (1.0, sr * 0.45, f);
        const double A = std::pow (10.0, gainDb / 40.0), w0 = juce::MathConstants<double>::twoPi * f / sr;
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q), sA = std::sqrt (A);
        double b0, b1, b2, a0, a1, a2;
        switch (t)
        {
            case Type::lowPass:  b0 = (1 - cw) / 2; b1 = 1 - cw;    b2 = b0;     a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::highPass: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0;     a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::bandPass: b0 = alpha;        b1 = 0;         b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::peak:
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
                a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
            case Type::lowShelf:
                b0 = A * ((A + 1) - (A - 1) * cw + 2 * sA * alpha);
                b1 = 2 * A * ((A - 1) - (A + 1) * cw);
                b2 = A * ((A + 1) - (A - 1) * cw - 2 * sA * alpha);
                a0 = (A + 1) + (A - 1) * cw + 2 * sA * alpha;
                a1 = -2 * ((A - 1) + (A + 1) * cw);
                a2 = (A + 1) + (A - 1) * cw - 2 * sA * alpha; break;
            case Type::highShelf:
            default:
                b0 = A * ((A + 1) + (A - 1) * cw + 2 * sA * alpha);
                b1 = -2 * A * ((A - 1) + (A + 1) * cw);
                b2 = A * ((A + 1) + (A - 1) * cw - 2 * sA * alpha);
                a0 = (A + 1) - (A - 1) * cw + 2 * sA * alpha;
                a1 = 2 * ((A - 1) - (A + 1) * cw);
                a2 = (A + 1) - (A - 1) * cw - 2 * sA * alpha; break;
        }
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    double magnitudeDb (double f, double sr) const
    {
        const auto z = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / sr); // z^-1
        const auto h = (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z);
        return 20.0 * std::log10 (std::abs (h) + 1e-12);
    }
};

struct Biquad
{
    BiquadCoeffs c;
    double z1 = 0, z2 = 0;

    inline double process (double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void reset() noexcept { z1 = z2 = 0; }
};

using BT = BiquadCoeffs::Type;

//==============================================================================
// ITU-R BS.1770 loudness: momentary (400 ms), short-term (3 s) and gated integrated.
class LoudnessMeter
{
public:
    std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f }, integrated { -100.0f };
    std::atomic<double> accEnergy { 0.0 };   // gated energy sum since requestAccumReset (used by auto-gain)
    std::atomic<int> accBlocks { 0 };
    std::atomic<int> accResets { 0 };        // bumped when a requested accumulator reset has been applied

    void prepare (double sr)
    {
        const auto shelf = BiquadCoeffs::make (BT::highShelf, sr, 1681.974450955533, 0.7071752369554196, 3.999843853973347);
        const auto hp    = BiquadCoeffs::make (BT::highPass, sr, 38.13547087602444, 0.5003270373238773);
        for (int ch = 0; ch < 2; ++ch) { pre[ch] = { shelf }; rlb[ch] = { hp }; }
        hopLen = std::max (1, (int) std::lround (sr * 0.1));
        hopPos = 0; hopAcc = 0; ring.fill (0); ringCount = 0; ringIdx = 0;
        clearHistogram();
        momentary = -100.0f; shortTerm = -100.0f; integrated = -100.0f;
    }

    void requestIntegratedReset() noexcept { resetIntReq = true; }
    void requestAccumReset() noexcept      { resetAccReq = true; }

    void process (const float* l, const float* r, int n) noexcept
    {
        if (resetIntReq.exchange (false)) { clearHistogram(); integrated = -100.0f; }
        if (resetAccReq.exchange (false)) { accE = 0; accN = 0; skip = 4; accEnergy = 0.0; accBlocks = 0; ++accResets; }

        for (int i = 0; i < n; ++i)
        {
            const double kl = rlb[0].process (pre[0].process (l[i]));
            const double kr = rlb[1].process (pre[1].process (r[i]));
            hopAcc += kl * kl + kr * kr;
            if (++hopPos >= hopLen) { endHop (hopAcc / hopLen); hopAcc = 0; hopPos = 0; }
        }
    }

    static float toLufs (double ms) noexcept { return ms > 1e-12 ? (float) (-0.691 + 10.0 * std::log10 (ms)) : -100.0f; }

private:
    static constexpr int histBins = 800; // 0.1 LU bins, -70..+10 LUFS
    Biquad pre[2], rlb[2];
    int hopLen = 4800, hopPos = 0;
    double hopAcc = 0;
    std::array<double, 30> ring {};
    int ringCount = 0, ringIdx = 0;
    std::array<int, histBins> histCount {};
    std::array<double, histBins> histEnergy {};
    double accE = 0;
    int accN = 0, skip = 0;
    std::atomic<bool> resetIntReq { false }, resetAccReq { false };

    void clearHistogram() noexcept { histCount.fill (0); histEnergy.fill (0); }

    double meanOfLast (int k) const noexcept
    {
        k = std::min (k, ringCount);
        double s = 0;
        for (int j = 1; j <= k; ++j) s += ring[(size_t) ((ringIdx - j + 30) % 30)];
        return k > 0 ? s / k : 0.0;
    }

    void endHop (double ms) noexcept
    {
        ring[(size_t) ringIdx] = ms;
        ringIdx = (ringIdx + 1) % 30;
        ringCount = std::min (ringCount + 1, 30);

        const double m4 = meanOfLast (4);
        const float mom = toLufs (m4);
        momentary.store (mom);
        shortTerm.store (toLufs (meanOfLast (30)));
        if (ringCount < 4 || mom <= -70.0f) return;   // absolute gate

        const int bin = juce::jlimit (0, histBins - 1, (int) ((mom + 70.0f) * 10.0f));
        histCount[(size_t) bin]++;
        histEnergy[(size_t) bin] += m4;
        integrated.store (computeIntegrated());

        if (skip > 0) { --skip; return; }               // drop blocks that still hold pre-reset audio
        accE += m4; ++accN;
        accEnergy.store (accE); accBlocks.store (accN);
    }

    float computeIntegrated() const noexcept
    {
        double e = 0; long long c = 0;
        for (int b = 0; b < histBins; ++b) { e += histEnergy[(size_t) b]; c += histCount[(size_t) b]; }
        if (c == 0) return -100.0f;
        const float rel = toLufs (e / (double) c) - 10.0f;  // relative gate
        const int first = juce::jlimit (0, histBins, (int) std::ceil ((rel + 70.0f) * 10.0f));
        e = 0; c = 0;
        for (int b = first; b < histBins; ++b) { e += histEnergy[(size_t) b]; c += histCount[(size_t) b]; }
        return c > 0 ? toLufs (e / (double) c) : -100.0f;
    }
};

//==============================================================================
// Stereo-linked RMS bus compressor, soft knee, 60 Hz sidechain high-pass so the kick sub doesn't pump it.
class GlueCompressor
{
public:
    static constexpr int histBins = 160; // detector level histogram: 0.5 dB bins from -80 dBFS

    void prepare (double sr)
    {
        fs = sr;
        const auto hp = BiquadCoeffs::make (BT::highPass, sr, 60.0, 0.7071);
        sc[0] = { hp }; sc[1] = { hp };
        rmsCoef = std::exp (-1.0 / (0.005 * sr));
        env = 0; red = 0;
    }

    void setParams (float thrDb, float ratio, float attackMs, float releaseMs) noexcept
    {
        thr = thrDb;
        slope = 1.0f - 1.0f / ratio;
        attCoef = std::exp (-1.0 / (attackMs * 0.001 * fs));
        relCoef = std::exp (-1.0 / (releaseMs * 0.001 * fs));
    }

    // Returns the block's max gain reduction in dB. If hist != nullptr the detector level is logged into it.
    float process (float* l, float* r, int n, float mix, std::atomic<int>* hist) noexcept
    {
        float maxRed = 0;
        for (int i = 0; i < n; ++i)
        {
            const double scl = sc[0].process (l[i]), scr = sc[1].process (r[i]);
            const double e = 0.5 * (scl * scl + scr * scr);
            env = e + (env - e) * rmsCoef;
            const float lvl = powToDb (env, -100.0f);

            if (hist != nullptr && (++histTick & 15) == 0)
                hist[juce::jlimit (0, histBins - 1, (int) ((lvl + 80.0f) * 2.0f))].fetch_add (1, std::memory_order_relaxed);

            const float over = lvl - thr;
            float target = 0;
            if (2.0f * over > knee)       target = slope * over;
            else if (2.0f * over > -knee) { const float k = over + knee * 0.5f; target = slope * k * k / (2.0f * knee); }

            red = target + (red - target) * (target > red ? attCoef : relCoef);
            maxRed = std::max (maxRed, (float) red);
            const float g = 1.0f - mix + mix * dbToGain (-(float) red);
            l[i] *= g; r[i] *= g;
        }
        return maxRed;
    }

private:
    double fs = 48000, rmsCoef = 0, attCoef = 0, relCoef = 0, env = 0, red = 0;
    float thr = -12, slope = 0.5f, knee = 6.0f;
    unsigned histTick = 0;
    Biquad sc[2];
};

//==============================================================================
// Brickwall lookahead limiter: sliding-window minimum of the required gain, release smoothing,
// then a box average of the same length. Audio is delayed by L-1 so the averaged gain is
// always <= the required gain when the peak sample is output.
class LookaheadLimiter
{
public:
    void prepare (int lookahead)
    {
        L = std::max (1, lookahead);
        cap = L + 1;
        for (auto& d : delay) d.assign ((size_t) L, 0.0f);
        box.assign ((size_t) L, 1.0f);
        boxSum = L;
        dqVal.assign ((size_t) cap, 1.0f);
        dqIdx.assign ((size_t) cap, 0);
        head = tail = count = 0; pos = boxPos = 0; t = 0; g2 = 1.0f;
    }

    void setParams (float ceilingLin, float releaseMs, double rate) noexcept
    {
        ceiling = ceilingLin;
        relCoef = (float) std::exp (-1.0 / (releaseMs * 0.001 * rate));
    }

    float process (float* l, float* r, int n) noexcept
    {
        float minG = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float pk = std::max (std::abs (l[i]), std::abs (r[i]));
            const float req = pk > ceiling ? ceiling / pk : 1.0f;

            while (count > 0 && dqVal[(size_t) ((tail - 1 + cap) % cap)] >= req) { tail = (tail - 1 + cap) % cap; --count; }
            dqVal[(size_t) tail] = req; dqIdx[(size_t) tail] = t; tail = (tail + 1) % cap; ++count;
            while (dqIdx[(size_t) head] + L <= t) { head = (head + 1) % cap; --count; }
            const float g1 = dqVal[(size_t) head];

            g2 = g1 < g2 ? g1 : g1 + (g2 - g1) * relCoef;
            boxSum += g2 - box[(size_t) boxPos];
            box[(size_t) boxPos] = g2;
            boxPos = (boxPos + 1) % L;
            const float g = std::min (1.0f, (float) (boxSum / L));

            delay[0][(size_t) pos] = l[i];
            delay[1][(size_t) pos] = r[i];
            pos = (pos + 1) % L;
            l[i] = delay[0][(size_t) pos] * g;
            r[i] = delay[1][(size_t) pos] * g;
            minG = std::min (minG, g);
            ++t;
        }
        return minG;
    }

private:
    int L = 1, cap = 2, head = 0, tail = 0, count = 0, pos = 0, boxPos = 0;
    long long t = 0;
    float ceiling = 0.966f, relCoef = 0.999f, g2 = 1.0f;
    double boxSum = 1.0;
    std::vector<float> delay[2], box, dqVal;
    std::vector<long long> dqIdx;
};

//==============================================================================
// Kick vs bassline check. Detects kick hits as low-band transients, then averages the low-end
// envelope aligned to each kick (one beat long) plus the low spectrum in the kick zone vs the
// bass zone. Report() turns that into ducking depth, kick dominance and fundamental overlap.
class KickBassAnalyzer
{
public:
    static constexpr int binMs = 2, preBins = 15, postBins = 300, numBins = preBins + postBins;
    static constexpr int numBands = 9;
    static constexpr std::array<float, numBands> bandHz { 32, 40, 50, 63, 80, 100, 125, 160, 200 };

    std::array<std::atomic<float>, numBins> profile {};          // low-band power; index preBins = kick onset
    std::array<std::atomic<float>, numBands> kickSpec {}, bassSpec {};
    std::atomic<int> kicks { 0 };
    std::atomic<float> bpm { 145.0f };           // measured from the gaps between kicks, not the host tempo
    std::atomic<double> signalSeconds { 0.0 };
    std::atomic<bool> resetRequested { false };

    struct Report
    {
        bool valid = false;
        int verdict = 0;                 // 0 clean, 1 minor overlap, 2 fighting
        float duckDb = 0, kickOverBassDb = 0, overlapPct = 0, kickHz = 0, bassHz = 0;
        juce::String headline, advice;
    };

    void prepare (double sr)
    {
        fs = sr;
        for (int s = 0; s < 2; ++s)
        {
            hp[s] = { BiquadCoeffs::make (BT::highPass, sr, 30.0, 0.7071) };
            lp[s] = { BiquadCoeffs::make (BT::lowPass, sr, 150.0, 0.7071) };
        }
        for (int b = 0; b < numBands; ++b) bp[b] = { BiquadCoeffs::make (BT::bandPass, sr, bandHz[(size_t) b], 4.3) };
        binLen = std::max (1, (int) std::lround (sr * binMs / 1000.0));
        fastCoef = std::exp (-1.0 / (0.004 * sr));
        slowCoef = std::exp (-1.0 / (0.2 * sr));
        reset();
    }

    void process (const float* l, const float* r, int n) noexcept
    {
        if (resetRequested.exchange (false)) reset();
        const double beat = beatSec * fs;
        // 0.36 s ignores bass notes on 16ths 2-4 yet catches every kick from 135 to 166 BPM
        const auto refractory = (long long) (0.36 * fs);
        const auto kickZone = (long long) (0.04 * fs);
        const auto bassFrom = (long long) (0.3 * beat), bassTo = (long long) (0.9 * beat);
        long long active = 0;

        for (int i = 0; i < n; ++i)
        {
            const double m = 0.5 * ((double) l[i] + (double) r[i]);
            const double y = lp[1].process (lp[0].process (hp[1].process (hp[0].process (m))));
            const double p = y * y;
            fast = p + (fast - p) * fastCoef;
            slow = p + (slow - p) * slowCoef;
            if (slow > 1e-7) ++active;

            std::array<double, numBands> band;
            for (int b = 0; b < numBands; ++b) band[(size_t) b] = bp[b].process (m);

            ++sinceOnset;
            if (recording)
            {
                const bool inKick = sinceOnset < kickZone, inBass = sinceOnset >= bassFrom && sinceOnset < bassTo;
                for (int b = 0; b < numBands; ++b)
                {
                    const double e = band[(size_t) b] * band[(size_t) b];
                    if (inKick) kickAcc[(size_t) b] += e;
                    if (inBass) bassAcc[(size_t) b] += e;
                }
                if (inBass) ++bassSamples;
                if (sinceOnset < kickZone) curPeak = std::max (curPeak, fast);
            }

            if (fast < 1.5 * slow) armed = true;
            if (armed && sinceOnset > refractory && fast > 3.0 * slow && fast > 1e-6 && fast > 0.3 * kickRef)
                onset();

            binAcc += p;
            if (++binPos >= binLen) { pushBin (binAcc / binLen); binAcc = 0; binPos = 0; }
        }
        signalSeconds.store (signalSeconds.load() + (double) active / fs);
    }

    Report report() const
    {
        Report rep;
        const int k = kicks.load();
        if (k < 8)
        {
            rep.headline = signalSeconds.load() > 6.0 && k == 0 ? "No clear kick found" : "Listening... play a section with kick + bass";
            rep.advice = signalSeconds.load() > 6.0 && k == 0
                       ? "The low end has no distinct kick transient - the bass is probably masking the kick."
                       : "Needs about 8 kicks (" + juce::String (k) + " so far).";
            return rep;
        }
        const double binsPerBeat = 60.0 / bpm.load() * 1000.0 / binMs;
        auto mean = [this] (int from, int to)
        {
            double s = 0; int c = 0;
            for (int j = std::max (0, from); j < std::min (numBins, to); ++j) { s += profile[(size_t) j].load(); ++c; }
            return c > 0 ? s / c : 0.0;
        };
        double kickPeak = 0;
        for (int j = preBins; j < preBins + 30; ++j) kickPeak = std::max (kickPeak, (double) profile[(size_t) j].load());
        const double preKick = mean (preBins - 10, preBins - 2);
        const double bass = mean (preBins + (int) (0.3 * binsPerBeat), preBins + (int) (0.9 * binsPerBeat));

        rep.valid = true;
        rep.duckDb = powToDb (bass / std::max (1e-20, preKick), -60.0f);
        rep.kickOverBassDb = powToDb (kickPeak / std::max (1e-20, bass), -60.0f);

        double ks = 0, bs = 0;
        int ki = 0, bi = 0;
        for (int b = 0; b < numBands; ++b)
        {
            ks += kickSpec[(size_t) b].load(); bs += bassSpec[(size_t) b].load();
            if (kickSpec[(size_t) b].load() > kickSpec[(size_t) ki].load()) ki = b;
            if (bassSpec[(size_t) b].load() > bassSpec[(size_t) bi].load()) bi = b;
        }
        double ov = 0;
        for (int b = 0; b < numBands; ++b)
            ov += std::min (kickSpec[(size_t) b].load() / std::max (1e-20, ks), bassSpec[(size_t) b].load() / std::max (1e-20, bs));
        rep.overlapPct = (float) (ov * 100.0);
        rep.kickHz = bandHz[(size_t) ki];
        rep.bassHz = bandHz[(size_t) bi];

        int score = 0;
        const bool tail = rep.duckDb < 6.0f, loudBass = rep.kickOverBassDb < 5.0f, sameNote = ki == bi && rep.overlapPct > 70.0f;
        score += rep.duckDb < 1.0f ? 3 : (rep.duckDb < 3.0f ? 2 : (tail ? 1 : 0));   // no gap before the kick at all = fighting
        score += rep.kickOverBassDb < 2.0f ? 2 : (loudBass ? 1 : 0);
        score += sameNote ? 1 : 0;
        rep.verdict = score == 0 ? 0 : (score <= 2 ? 1 : 2);
        rep.headline = rep.verdict == 0 ? "Kick & bass are clean" : (rep.verdict == 1 ? "Slight kick/bass overlap" : "Kick & bass are fighting");

        if (rep.duckDb < 3.0f || (tail && ! loudBass))
            rep.advice = "Bass sustains into the kick - shorten/gate the bass notes or sidechain the bass 4-8 dB from the kick.";
        else if (loudBass)
            rep.advice = "Bass is as loud as the kick hit - drop the bass 1-3 dB below 100 Hz or give the kick more body.";
        else if (sameNote)
            rep.advice = "Both peak around " + juce::String (juce::roundToInt (rep.kickHz)) + " Hz - retune kick or bass apart, or notch the bass there.";
        else
            rep.advice = "Kick and bassline take turns cleanly - tight low end.";
        return rep;
    }

private:
    double fs = 48000, fastCoef = 0, slowCoef = 0, fast = 0, slow = 0, binAcc = 0, kickRef = 0, curPeak = 0, beatSec = 60.0 / 145.0;
    Biquad hp[2], lp[2], bp[numBands];
    int binLen = 96, binPos = 0, recPos = 0;
    long long sinceOnset = 0, bassSamples = 0;
    bool armed = true, recording = false;
    std::array<float, preBins> history {};
    int histPos = 0;
    std::array<float, numBins> rec {};
    std::array<double, numBands> kickAcc {}, bassAcc {};

    void reset() noexcept
    {
        for (auto& v : profile) v.store (0.0f);
        for (auto& v : kickSpec) v.store (0.0f);
        for (auto& v : bassSpec) v.store (0.0f);
        kicks = 0; signalSeconds = 0.0; beatSec = 60.0 / 145.0; bpm = 145.0f;
        kickRef = 0; recording = false; armed = true; sinceOnset = 1 << 30;
    }

    void pushBin (double v) noexcept
    {
        history[(size_t) histPos] = (float) v;
        histPos = (histPos + 1) % preBins;
        if (! recording) return;
        rec[(size_t) (preBins + recPos)] = (float) v;
        if (++recPos >= postBins) commit();
    }

    void onset() noexcept
    {
        if (recording) commit();
        const double gap = (double) sinceOnset / fs;
        if (gap < 0.6)   // one beat (>= 100 BPM); longer gaps mean a missed kick or a break
        {
            beatSec = 0.8 * beatSec + 0.2 * gap;
            bpm.store ((float) (60.0 / beatSec));
        }
        for (int j = 0; j < preBins; ++j) rec[(size_t) j] = history[(size_t) ((histPos + j) % preBins)];
        recording = true; armed = false;
        recPos = 0; sinceOnset = 0; bassSamples = 0; curPeak = fast;
        kickAcc.fill (0); bassAcc.fill (0);
    }

    void commit() noexcept
    {
        recording = false;
        kickRef = kickRef <= 0 ? curPeak : 0.8 * kickRef + 0.2 * curPeak;
        const int k = kicks.load();
        const float a = std::max (1.0f / (float) (k + 1), 0.08f);   // running average over ~the last 12 kicks
        for (int j = 0; j < preBins + recPos; ++j)
            profile[(size_t) j].store (profile[(size_t) j].load() * (1.0f - a) + rec[(size_t) j] * a);
        if (bassSamples > 0)
            for (int b = 0; b < numBands; ++b)
            {
                kickSpec[(size_t) b].store (kickSpec[(size_t) b].load() * (1.0f - a) + (float) (kickAcc[(size_t) b] / (0.04 * fs)) * a);
                bassSpec[(size_t) b].store (bassSpec[(size_t) b].load() * (1.0f - a) + (float) (bassAcc[(size_t) b] / (double) bassSamples) * a);
            }
        kicks.store (k + 1);
    }
};
} // namespace gm
