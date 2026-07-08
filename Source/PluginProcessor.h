#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <vector>

//==============================================================================
// AcoGzzio (アコグッジオ) - real-time acoustic guitar enhancer
//   Low Cut -> Mud -> Presence -> Air -> Compressor -> Warmth -> Mix -> Reverb
//   + zero-latency chromatic tuner (analysis only, audio passes through untouched)
//==============================================================================
class AcoGujjioProcessor : public juce::AudioProcessor
{
public:
    AcoGujjioProcessor();
    ~AcoGujjioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi()  const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; } // reverb tail

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "PARAMS", createParameterLayout() };

    //== Tuner support (read by the editor on a GUI timer; lock-free single ring) ==
    static constexpr int tunerSize = 2048;
    void   readTunerBuffer (std::vector<float>& dest) const;
    double getTunerSampleRate() const noexcept { return currentSampleRate; }

    //== Metering (read by the editor's timer; linear 0..1-ish, dB for GR) ==
    float getInputLevel()  const noexcept { return meterIn.load();  }
    float getOutputLevel() const noexcept { return meterOut.load(); }
    float getGainReductionDb() const noexcept { return meterGR.load(); }

private:
    using Filter       = juce::dsp::IIR::Filter<float>;
    using Coefficients = juce::dsp::IIR::Coefficients<float>;
    using StereoFilter = juce::dsp::ProcessorDuplicator<Filter, Coefficients>;

    StereoFilter lowCut, mud, presence, air, exciterHP;
    juce::dsp::Compressor<float> comp;
    juce::dsp::Gain<float>       makeup;
    juce::dsp::Reverb            reverb;

    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> exciteBuffer;
    double currentSampleRate = 44100.0;

    std::vector<float> widthBuf;
    int widthWrite = 0;
    int widthDelaySamples = 0;

    float                 tunerBuf[tunerSize] = {};
    std::atomic<int>      tunerPos { 0 };

    // Noise gate (zero latency, one-pole envelope follower + gain smoother)
    float gateEnv       = 0.0f;
    float gateGain      = 1.0f;
    float gateEnvAtk    = 0.0f;   // envelope follower attack coeff
    float gateEnvRel    = 0.0f;   // envelope follower release coeff
    float gateOpenCoef  = 0.0f;   // gain smoother: opening speed
    float gateCloseCoef = 0.0f;   // gain smoother: closing speed

    // Meter values published to the GUI
    std::atomic<float> meterIn  { 0.0f };
    std::atomic<float> meterOut { 0.0f };
    std::atomic<float> meterGR  { 0.0f };

    void updateParameters();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcoGujjioProcessor)
};
