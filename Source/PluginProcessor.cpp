#include <cmath>
#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
AcoGujjioProcessor::AcoGujjioProcessor()
    : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
AcoGujjioProcessor::createParameterLayout()
{
    using P = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto freqRange = [] (float lo, float hi) {
        R r (lo, hi, 1.0f);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return r;
    };

    using A = juce::AudioParameterFloatAttributes;
    auto unit = [] (const char* u) { return A().withLabel (u); };
    auto pid  = [] (const char* id) { return juce::ParameterID { id, 1 }; };

    layout.add (std::make_unique<P>(pid ("lowcut"),   "Low Cut",    freqRange (20.0f, 300.0f),  75.0f,  unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("gate"),     "Gate",       R (-80.0f, 0.0f, 0.5f),    -80.0f,  unit ("dB")));
    layout.add (std::make_unique<P>(pid ("refpitch"), "Ref Pitch",  R (415.0f, 445.0f, 1.0f), 440.0f,  unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("mudfreq"),  "Mud Freq",   freqRange (100.0f, 800.0f), 220.0f, unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("mudgain"),  "Mud Cut",    R (-18.0f, 0.0f, 0.1f),     -4.0f,  unit ("dB")));
    layout.add (std::make_unique<P>(pid ("presence"), "Presence",   R (-12.0f, 12.0f, 0.1f),     0.0f,  unit ("dB")));
    layout.add (std::make_unique<P>(pid ("air"),      "Air",        R (0.0f,   12.0f, 0.1f),     3.0f,  unit ("dB")));
    layout.add (std::make_unique<P>(pid ("thresh"),   "Threshold",  R (-48.0f, 0.0f, 0.1f),    -20.0f,  unit ("dB")));
    layout.add (std::make_unique<P>(pid ("ratio"),    "Ratio",      R (1.0f,   10.0f, 0.1f),     3.0f,  unit (":1")));
    layout.add (std::make_unique<P>(pid ("attack"),   "Attack",     R (1.0f,  200.0f, 1.0f),    10.0f,  unit ("ms")));
    layout.add (std::make_unique<P>(pid ("release"),  "Release",    R (20.0f, 600.0f, 1.0f),   150.0f,  unit ("ms")));
    layout.add (std::make_unique<P>(pid ("drive"),    "Warmth",     R (0.0f,  100.0f, 1.0f),    20.0f,  unit ("%")));
    layout.add (std::make_unique<P>(pid ("enhance"),  "Enhance",    R (0.0f,  100.0f, 1.0f),    12.0f,  unit ("%")));
    layout.add (std::make_unique<P>(pid ("makeup"),   "Makeup",     R (0.0f,  18.0f, 0.1f),      3.0f,  unit ("dB")));
    layout.add (std::make_unique<P>(pid ("mix"),      "Mix",        R (0.0f, 100.0f, 1.0f),    100.0f,  unit ("%")));
    layout.add (std::make_unique<P>(pid ("width"),    "Width",      R (0.0f, 100.0f, 1.0f),      0.0f,  unit ("%")));
    layout.add (std::make_unique<P>(pid ("revsize"),  "Rev Size",   R (0.0f, 100.0f, 1.0f),     25.0f,  unit ("%")));
    layout.add (std::make_unique<P>(pid ("revmix"),   "Reverb",     R (0.0f, 100.0f, 1.0f),      8.0f,  unit ("%")));

    return layout;
}

//==============================================================================
void AcoGujjioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = sampleRate;
    spec.maximumBlockSize = (juce::uint32) samplesPerBlock;
    spec.numChannels      = 2;

    lowCut.prepare (spec);
    mud.prepare (spec);
    presence.prepare (spec);
    air.prepare (spec);
    exciterHP.prepare (spec);

    comp.prepare (spec);
    comp.setAttack (10.0f);
    comp.setRelease (150.0f);

    makeup.prepare (spec);
    makeup.setRampDurationSeconds (0.02);

    reverb.prepare (spec);

    dryBuffer.setSize (2, samplesPerBlock, false, false, true);
    exciteBuffer.setSize (2, samplesPerBlock, false, false, true);

    widthBuf.assign ((size_t) ((int) (0.05 * sampleRate) + 4), 0.0f);
    widthWrite = 0;
    widthDelaySamples = (int) (0.012 * sampleRate);   // ~12 ms decorrelation

    std::fill (std::begin (tunerBuf), std::end (tunerBuf), 0.0f);
    tunerPos.store (0);

    // gate time constants (fixed: 5ms env attack, 80ms env release, 8ms open, 120ms close)
    gateEnvAtk    = 1.0f - std::exp (-1.0f / (0.005f  * (float) sampleRate));
    gateEnvRel    = 1.0f - std::exp (-1.0f / (0.080f  * (float) sampleRate));
    gateOpenCoef  = 1.0f - std::exp (-1.0f / (0.008f  * (float) sampleRate));
    gateCloseCoef = 1.0f - std::exp (-1.0f / (0.120f  * (float) sampleRate));
    gateEnv = 0.0f; gateGain = 1.0f;

    setLatencySamples (0);   // real-time: no added latency (SYNCROOM-friendly)

    updateParameters();
}

void AcoGujjioProcessor::updateParameters()
{
    const auto sr       = currentSampleRate;
    const auto lowCutHz = apvts.getRawParameterValue ("lowcut")->load();
    const auto mudHz    = apvts.getRawParameterValue ("mudfreq")->load();
    const auto mudDb    = apvts.getRawParameterValue ("mudgain")->load();
    const auto presDb   = apvts.getRawParameterValue ("presence")->load();
    const auto airDb    = apvts.getRawParameterValue ("air")->load();
    const auto threshDb = apvts.getRawParameterValue ("thresh")->load();
    const auto ratio    = apvts.getRawParameterValue ("ratio")->load();
    const auto makeupDb = apvts.getRawParameterValue ("makeup")->load();

    auto toGain = [] (float db) { return juce::Decibels::decibelsToGain (db); };

    *lowCut.state   = *Coefficients::makeHighPass  (sr, lowCutHz, 0.707f);
    *mud.state      = *Coefficients::makePeakFilter (sr, mudHz, 1.0f, toGain (mudDb));
    *presence.state = *Coefficients::makePeakFilter (sr, 4000.0, 0.9f, toGain (presDb));
    *air.state      = *Coefficients::makeHighShelf  (sr, 12000.0, 0.707f, toGain (airDb));
    *exciterHP.state = *Coefficients::makeHighPass  (sr, 3000.0, 0.707f);

    comp.setThreshold (threshDb);
    comp.setRatio     (ratio);
    comp.setAttack    (apvts.getRawParameterValue ("attack")->load());
    comp.setRelease   (apvts.getRawParameterValue ("release")->load());
    makeup.setGainDecibels (makeupDb);

    juce::dsp::Reverb::Parameters rp;
    rp.roomSize = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("revsize")->load() * 0.01f);
    rp.damping  = 0.5f;
    rp.width    = 1.0f;
    rp.wetLevel = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("revmix")->load() * 0.01f);
    rp.dryLevel = 1.0f;
    rp.freezeMode = 0.0f;
    reverb.setParameters (rp);
}

//==============================================================================
bool AcoGujjioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void AcoGujjioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numCh      = buffer.getNumChannels();
    const auto numSamples = buffer.getNumSamples();

    updateParameters();

    // clean copy for dry/wet AND for the tuner (so the tuner reads the played note)
    dryBuffer.makeCopyOf (buffer, true);

    // ---- feed the tuner ring (dry mono), lock-free single writer ----
    {
        const float* dl = dryBuffer.getReadPointer (0);
        const float* dr = dryBuffer.getReadPointer (juce::jmin (1, dryBuffer.getNumChannels() - 1));
        int pos = tunerPos.load (std::memory_order_relaxed);
        for (int n = 0; n < numSamples; ++n)
        {
            tunerBuf[pos] = 0.5f * (dl[n] + dr[n]);
            pos = (pos + 1) % tunerSize;
        }
        tunerPos.store (pos, std::memory_order_release);
    }

    // ---- input level meter (pre-processing peak, ballistic hold) ----
    {
        float pk = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* p = dryBuffer.getReadPointer (ch);
            for (int n = 0; n < numSamples; ++n)
                pk = juce::jmax (pk, std::abs (p[n]));
        }
        const float cur = meterIn.load();
        meterIn.store (pk > cur ? pk : cur * 0.985f);  // fast up, slow fall
    }

    // ---- noise gate (before EQ, zero latency) ----
    {
        const float gateThr = juce::Decibels::decibelsToGain (
                                  apvts.getRawParameterValue ("gate")->load());
        for (int n = 0; n < numSamples; ++n)
        {
            // envelope follower: peak across channels
            float inPk = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
                inPk = juce::jmax (inPk, std::abs (buffer.getSample (ch, n)));
            const float envCoef = inPk > gateEnv ? gateEnvAtk : gateEnvRel;
            gateEnv = gateEnv + envCoef * (inPk - gateEnv);

            // gain smoother: open above threshold, close below
            const float target = gateEnv >= gateThr ? 1.0f : 0.0f;
            const float gCoef  = target > gateGain ? gateOpenCoef : gateCloseCoef;
            gateGain = gateGain + gCoef * (target - gateGain);

            for (int ch = 0; ch < numCh; ++ch)
                buffer.setSample (ch, n, buffer.getSample (ch, n) * gateGain);
        }
    }

    // ---- main chain ----
    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    lowCut.process   (ctx);
    mud.process      (ctx);
    presence.process (ctx);
    air.process      (ctx);

    // measure peak before/after comp for gain-reduction meter
    float preCompPk = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* p = buffer.getReadPointer (ch);
        for (int n = 0; n < numSamples; ++n)
            preCompPk = juce::jmax (preCompPk, std::abs (p[n]));
    }
    preCompPk = juce::jmax (preCompPk, 1e-7f);

    comp.process (ctx);

    {
        float postCompPk = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* p = buffer.getReadPointer (ch);
            for (int n = 0; n < numSamples; ++n)
                postCompPk = juce::jmax (postCompPk, std::abs (p[n]));
        }
        const float grDb = 20.0f * std::log10 (
                               juce::jmax (postCompPk, 1e-7f) / preCompPk);
        const float curGR = meterGR.load();
        meterGR.store (grDb < curGR ? grDb : curGR * 0.90f + grDb * 0.10f);
    }

    makeup.process (ctx);

    // ---- Warmth (soft saturation) + dry/wet ----
    const float wet      = apvts.getRawParameterValue ("mix")->load() * 0.01f;
    const float dry      = 1.0f - wet;
    const float driveAmt = apvts.getRawParameterValue ("drive")->load() * 0.01f;
    const bool  doSat    = driveAmt > 0.001f;
    const float k        = 1.0f + driveAmt * 6.0f;

    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* w = buffer.getWritePointer (ch);
        auto* d = dryBuffer.getReadPointer (juce::jmin (ch, dryBuffer.getNumChannels() - 1));
        for (int n = 0; n < numSamples; ++n)
        {
            float x = w[n];
            if (doSat)
                x = std::tanh (x * k) / k;
            w[n] = x * wet + d[n] * dry;
        }
    }

    // ---- Enhancer (high-frequency harmonic exciter, zero latency) ----
    const float enhAmt = apvts.getRawParameterValue ("enhance")->load() * 0.01f;
    if (enhAmt > 0.001f)
    {
        exciteBuffer.makeCopyOf (buffer, true);
        juce::dsp::AudioBlock<float> eblock (exciteBuffer);
        juce::dsp::ProcessContextReplacing<float> ectx (eblock);
        exciterHP.process (ectx);   // isolate the high band (~3 kHz+)

        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* w = buffer.getWritePointer (ch);
            auto* e = exciteBuffer.getReadPointer (juce::jmin (ch, exciteBuffer.getNumChannels() - 1));
            for (int n = 0; n < numSamples; ++n)
            {
                const float hp   = e[n];
                const float harm = std::tanh (hp * 3.0f) - hp;   // newly generated harmonics
                w[n] += harm * enhAmt * 1.5f;
            }
        }
    }

    // ---- Stereo Width (mono-safe: L+R sums back to centre, no comb filtering) ----
    const float widthAmt = apvts.getRawParameterValue ("width")->load() * 0.01f;
    if (numCh >= 2 && widthAmt > 0.001f && (int) widthBuf.size() > widthDelaySamples + 1)
    {
        auto* L = buffer.getWritePointer (0);
        auto* R = buffer.getWritePointer (1);
        const int   sz = (int) widthBuf.size();
        const float kk = widthAmt * 0.9f;
        for (int n = 0; n < numSamples; ++n)
        {
            const float mid = 0.5f * (L[n] + R[n]);
            int rp = widthWrite - widthDelaySamples; if (rp < 0) rp += sz;
            const float d = widthBuf[(size_t) rp];
            widthBuf[(size_t) widthWrite] = mid;
            widthWrite = (widthWrite + 1) % sz;
            L[n] = mid + kk * d;
            R[n] = mid - kk * d;
        }
    }

    // ---- Reverb (zero latency, applied last) ----
    juce::dsp::AudioBlock<float> rblock (buffer);
    juce::dsp::ProcessContextReplacing<float> rctx (rblock);
    reverb.process (rctx);

    // ---- output level meter ----
    {
        float pk = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* p = buffer.getReadPointer (ch);
            for (int n = 0; n < numSamples; ++n)
                pk = juce::jmax (pk, std::abs (p[n]));
        }
        const float cur = meterOut.load();
        meterOut.store (pk > cur ? pk : cur * 0.985f);
    }
}

//==============================================================================
void AcoGujjioProcessor::readTunerBuffer (std::vector<float>& dest) const
{
    dest.resize (tunerSize);
    const int pos = tunerPos.load (std::memory_order_acquire);
    for (int i = 0; i < tunerSize; ++i)
        dest[(size_t) i] = tunerBuf[(pos + i) % tunerSize];   // oldest -> newest
}

//==============================================================================
juce::AudioProcessorEditor* AcoGujjioProcessor::createEditor()
{
    return new AcoGujjioEditor (*this);
}

void AcoGujjioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void AcoGujjioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AcoGujjioProcessor();
}
