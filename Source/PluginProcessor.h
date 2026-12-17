#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

class NightdriveProcessor : public juce::AudioProcessor
{
public:
    NightdriveProcessor();
    ~NightdriveProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NIGHTDRIVE"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> bassLevel { 0.0f };   // read by the editor to shake the car

private:
    using IIRCoefs   = juce::dsp::IIR::Coefficients<float>;
    using IIRFilter  = juce::dsp::IIR::Filter<float>;
    using Duplicated = juce::dsp::ProcessorDuplicator<IIRFilter, IIRCoefs>;
    using Lagrange   = juce::dsp::DelayLineInterpolationTypes::Lagrange3rd;

    void startGlitchSlice (float glitchAmount);

    double sampleRate = 44100.0;

    // block-based processors
    juce::dsp::Chorus<float> chorus;
    Duplicated lowShelf, midPeak, highShelf;
    juce::Reverb reverb;

    // per-sample processors
    juce::dsp::StateVariableTPTFilter<float> lpf;
    juce::dsp::DelayLine<float, Lagrange> echoDelay { 4 }, warpDelay { 4 };

    // smoothed controls
    juce::SmoothedValue<float> sDrive, sCrush, sEcho, sTime, sWarp, sOut, sMix, sTrunk, sDoor;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> sCutoff;

    juce::AudioBuffer<float> dryBuffer;

    // state
    float bassLP = 0.0f, bassCoef = 0.0f;
    float holdL = 0.0f, holdR = 0.0f, crushCounter = 0.0f;
    float echoLpL = 0.0f, echoLpR = 0.0f, warpLpL = 0.0f, warpLpR = 0.0f;
    float warpPhase = 0.0f, depthPhase = 0.0f;

    // glitch / stutter
    juce::Random rnd;
    std::vector<float> glL, glR;
    int glSize = 0, glWrite = 0, glStart = 0, glPos = 0, glLoopLen = 1, glSliceCount = 1;
    bool glActive = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NightdriveProcessor)
};
