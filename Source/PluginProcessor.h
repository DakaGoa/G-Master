#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP.h"
#include "Params.h"

namespace gm
{
class GMasterProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    GMasterProcessor();
    ~GMasterProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "G-Master"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return (int) getPresets().size(); }
    int getCurrentProgram() override { return juce::jmax (0, currentProgram); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    int getSelectedPreset() const { return currentProgram; }   // -1 = custom (set by Auto Master)

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (id::bypass); }

    juce::AudioProcessorValueTreeState apvts;

    //==== metering (written on the audio thread)
    std::atomic<float> inPeak[2] { -100.0f, -100.0f }, outPeak[2] { -100.0f, -100.0f };
    std::atomic<float> compGR { 0.0f }, limGR { 0.0f }, correlation { 1.0f };
    LoudnessMeter inLoud, outLoud;
    KickBassAnalyzer kickBass;
    void resetMeters() { outLoud.requestIntegratedReset(); truePeakHold = -100.0f; }
    std::atomic<float> truePeakHold { -100.0f };

    //==== spectrum (message thread only)
    static constexpr int fftOrder = 13, fftSize = 1 << fftOrder, numBins = fftSize / 2 + 1;
    const std::vector<float>& getSpectrumIn() const  { return specIn; }
    const std::vector<float>& getSpectrumOut() const { return specOut; }
    double getRate() const { return rate.load(); }
    std::array<BiquadCoeffs, 6> eqCoeffs() const { return makeEq (rate.load() > 0 ? rate.load() : 48000.0); }

    //==== auto master
    enum class AutoState { idle, listening, matching, done };
    void startAuto();
    void cancelAuto();
    AutoState getAutoState() const { return autoState; }
    float getAutoProgress() const { return autoProgress; }
    const juce::String& getAutoStatus() const { return autoStatus; }
    void analysisTick();   // driven by the timer; public so the offline test can drive it

private:
    void timerCallback() override { analysisTick(); }
    void processChunk (float* L, float* R, int n);
    std::array<BiquadCoeffs, 6> makeEq (double sr) const;
    void setParam (const char* pid, float value);
    float param (const char* pid) const { return apvts.getRawParameterValue (pid)->load(); }
    void computeAutoSettings();
    float autoDriveFor (float limGainDb) const;

    std::atomic<double> rate { 0.0 };
    int maxChunk = 512, latency = 0;
    int currentProgram = 0;

    // DSP
    Biquad eq[2][6];
    std::array<float, 10> eqCache {};
    GlueCompressor comp;
    Biquad sideHp[2];
    float sideHpFreq = -1.0f;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    LookaheadLimiter limiter;
    juce::SmoothedValue<float> inGainSm, widthSm, limGainSm, driveSm, bypassSm;
    std::vector<float> dryRing[2];
    int dryPos = 0;
    std::vector<float> dryTmp[2];
    double corrLR = 0, corrLL = 0, corrRR = 0;

    // analysis FIFOs: audio thread -> message thread (mono)
    struct MonoFifo
    {
        juce::AbstractFifo fifo { 1 << 15 };
        std::vector<float> data = std::vector<float> (1 << 15);
        void push (const float* l, const float* r, int n);
    } fifoIn, fifoOut;

    struct Spectrum
    {
        juce::dsp::FFT fft { fftOrder };
        juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
        std::vector<float> history = std::vector<float> (fftSize), work = std::vector<float> (2 * fftSize), power = std::vector<float> (numBins);
        int writePos = 0, fresh = 0;
        float frameRms = 0;
        template <typename OnFrame> void feed (MonoFifo&, OnFrame&&);
    } anaIn, anaOut;
    std::vector<float> specIn = std::vector<float> (numBins, -120.0f), specOut = std::vector<float> (numBins, -120.0f);

    // auto-master learning (accumulated on the audio thread while `learning` is set)
    std::atomic<bool> learning { false };
    std::atomic<double> learnSeconds { 0 }, learnPeak { 0 }, learnLL { 0 }, learnRR { 0 }, learnLR { 0 }, learnLowM { 0 }, learnLowS { 0 };
    std::array<std::atomic<int>, GlueCompressor::histBins> detHist {};
    Biquad lowMFilt[2], lowSFilt[2];
    std::vector<double> learnPow = std::vector<double> (numBins, 0.0);
    int learnFrames = 0, matchIter = 0, matchResetGen = 0;
    float autoPeakDb = 0, autoBaseDrive = 0;

    AutoState autoState = AutoState::idle;
    float autoProgress = 0;
    juce::String autoStatus { "Press AUTO MASTER and play the busiest part of your track" }, autoSummary;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GMasterProcessor)
};
} // namespace gm
