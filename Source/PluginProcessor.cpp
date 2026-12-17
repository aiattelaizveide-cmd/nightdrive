#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout NightdriveProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = [&] (const char* id, const char* name, float def = 0.0f)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                    NormalisableRange<float> (0.0f, 1.0f, 0.001f), def));
    };
    auto dbParam = [&] (const char* id, const char* name, float lo, float hi)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                    NormalisableRange<float> (lo, hi, 0.1f), 0.0f));
    };

    pct ("depth",  "Depth");
    pct ("drive",  "Drive");
    pct ("crush",  "Crush");
    pct ("chorus", "Chorus");
    pct ("echo",   "Echo");
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "time", 1 }, "Echo Time",
                NormalisableRange<float> (20.0f, 1000.0f, 1.0f, 0.45f), 280.0f));
    pct ("warp",   "Warp");
    pct ("glitch", "Glitch");
    pct ("verb",   "Verb");
    dbParam ("low",  "Low",  -12.0f, 12.0f);
    dbParam ("mid",  "Mid",  -12.0f, 12.0f);
    dbParam ("high", "High", -12.0f, 12.0f);
    dbParam ("out",  "Out",  -24.0f, 12.0f);
    pct ("mix",    "Mix", 1.0f);

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "windowsUp", 1 }, "Windows Up", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "trunk", 1 },     "Trunk Open", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "doors", 1 },     "Doors Open", false));

    return layout;
}

//==============================================================================
NightdriveProcessor::NightdriveProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool NightdriveProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo();
}

void NightdriveProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) samplesPerBlock, 2 };

    chorus.prepare (spec);
    chorus.reset();

    lowShelf.prepare (spec);
    midPeak.prepare (spec);
    highShelf.prepare (spec);
    lowShelf.state  = IIRCoefs::makeLowShelf  (sr, 100.0f,  0.7f, 1.0f);
    midPeak.state   = IIRCoefs::makePeakFilter(sr, 3000.0f, 0.9f, 1.0f);
    highShelf.state = IIRCoefs::makeHighShelf (sr, 9000.0f, 0.7f, 1.0f);
    lowShelf.reset(); midPeak.reset(); highShelf.reset();

    lpf.prepare (spec);
    lpf.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    lpf.reset();

    echoDelay.setMaximumDelayInSamples ((int) (sr * 1.2));
    echoDelay.prepare (spec);
    echoDelay.reset();

    warpDelay.setMaximumDelayInSamples ((int) (sr * 0.7));
    warpDelay.prepare (spec);
    warpDelay.reset();

    reverb.setSampleRate (sr);
    reverb.reset();

    glSize = (int) (sr * 2.0);
    glL.assign ((size_t) glSize, 0.0f);
    glR.assign ((size_t) glSize, 0.0f);
    glWrite = 0; glActive = false; glSliceCount = 1;

    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock));

    const double fast = 0.03, slow = 0.15;
    sDrive.reset (sr, fast);  sCrush.reset (sr, fast);
    sEcho.reset (sr, fast);   sWarp.reset (sr, fast);
    sTime.reset (sr, slow);   // slow = tape-style pitch glide when you turn TIME
    sOut.reset (sr, fast);    sMix.reset (sr, fast);
    sCutoff.reset (sr, 0.10);
    sTrunk.reset (sr, 0.02);  // fast: the subs hit almost instantly
    sDoor.reset (sr, 0.12);

    sDrive.setCurrentAndTargetValue (0.0f);  sCrush.setCurrentAndTargetValue (0.0f);
    sEcho.setCurrentAndTargetValue (0.0f);   sWarp.setCurrentAndTargetValue (0.0f);
    sTime.setCurrentAndTargetValue (280.0f);
    sOut.setCurrentAndTargetValue (1.0f);    sMix.setCurrentAndTargetValue (1.0f);
    sCutoff.setCurrentAndTargetValue (20000.0f);
    sTrunk.setCurrentAndTargetValue (0.0f);  sDoor.setCurrentAndTargetValue (0.0f);

    bassCoef = 1.0f - std::exp (-kTwoPi * 150.0f / (float) sr);
    bassLP = holdL = holdR = crushCounter = 0.0f;
    echoLpL = echoLpR = warpLpL = warpLpR = 0.0f;
    warpPhase = depthPhase = 0.0f;
}

//==============================================================================
void NightdriveProcessor::startGlitchSlice (float glitchAmount)
{
    glActive = false;
    glSliceCount = (int) (sampleRate * (0.07 + 0.15 * (double) rnd.nextFloat()));

    if (rnd.nextFloat() < glitchAmount * 0.6f)
    {
        glLoopLen = juce::jmax (512, glSliceCount >> rnd.nextInt (3));   // full, 1/2 or 1/4 slice
        glStart   = (glWrite - glLoopLen + glSize) % glSize;
        glPos     = 0;
        glActive  = true;
    }
}

//==============================================================================
void NightdriveProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    if (n <= 0 || buffer.getNumChannels() < 2)
        return;

    auto P = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const float depth  = P ("depth"),  drive  = P ("drive"), crush = P ("crush");
    const float chorusAmt = P ("chorus"), echo = P ("echo"), timeMs = P ("time");
    const float warp   = P ("warp"),   glitch = P ("glitch"), verb = P ("verb");
    const float lowDb  = P ("low"),    midDb = P ("mid"),    highDb = P ("high");
    const float outDb  = P ("out"),    mix   = P ("mix");
    const bool windowsUp = P ("windowsUp") > 0.5f;
    const bool trunkOpen = P ("trunk")     > 0.5f;
    const bool doorsOpen = P ("doors")     > 0.5f;

    // keep a dry copy for the Mix knob
    if (dryBuffer.getNumSamples() < n)
        dryBuffer.setSize (2, n, false, false, true);
    dryBuffer.copyFrom (0, 0, buffer, 0, 0, n);
    dryBuffer.copyFrom (1, 0, buffer, 1, 0, n);

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    const float sr = (float) sampleRate;

    // ---- bass meter (drives the car shake) --------------------------------
    {
        float sum = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            bassLP += bassCoef * (m - bassLP);
            sum += bassLP * bassLP;
        }
        bassLevel.store (juce::jlimit (0.0f, 1.0f, std::sqrt (sum / (float) n) * 5.0f));
    }

    // ---- set smoother targets ----------------------------------------------
    const float cutDepth = 20000.0f * std::pow (0.02f, depth);            // 20k -> 400 Hz
    const float cutWin   = windowsUp ? 2600.0f : 20000.0f;                // windows up = muffled
    sDrive.setTargetValue (drive);   sCrush.setTargetValue (crush);
    sEcho.setTargetValue (echo);     sTime.setTargetValue (timeMs);
    sWarp.setTargetValue (warp);
    sOut.setTargetValue (juce::Decibels::decibelsToGain (outDb));
    sMix.setTargetValue (mix);
    sCutoff.setTargetValue (juce::jmin (cutDepth, cutWin));
    sTrunk.setTargetValue (trunkOpen ? 1.0f : 0.0f);
    sDoor.setTargetValue  (doorsOpen ? 1.0f : 0.0f);

    // ======================= STAGE A: drive, crush, glitch, depth/window LP ===
    const float depthInc = kTwoPi * 0.35f / sr;
    for (int i = 0; i < n; ++i)
    {
        const float d = sDrive.getNextValue();
        const float c = sCrush.getNextValue();
        float cut     = sCutoff.getNextValue();
        float l = L[i], r = R[i];

        // drive: tanh saturation with a little asymmetry for warmth
        if (d > 0.001f)
        {
            const float pre  = std::exp (d * 3.45f);        // up to ~ +30 dB
            const float post = std::exp (-d * 1.4f);
            const float bias = 0.15f * d;
            const float tb = std::tanh (bias);
            l = (std::tanh (l * pre + bias) - tb) * post;
            r = (std::tanh (r * pre + bias) - tb) * post;
        }

        // crush: bit depth 16 -> 4, sample-rate hold 1x -> 16x
        if (c > 0.001f)
        {
            const float step = std::exp2 (16.0f - 12.0f * c - 1.0f);
            const float rate = 1.0f + 15.0f * c * c;
            crushCounter += 1.0f;
            if (crushCounter >= rate) { crushCounter -= rate; holdL = l; holdR = r; }
            const float cl = std::round (holdL * step) / step;
            const float cr = std::round (holdR * step) / step;
            const float w = juce::jmin (1.0f, c * 5.0f);
            l += w * (cl - l);
            r += w * (cr - r);
        }

        // glitch: stutter loops grabbed from the last ~100 ms
        glL[(size_t) glWrite] = l;
        glR[(size_t) glWrite] = r;
        if (--glSliceCount <= 0)
            startGlitchSlice (glitch);
        if (glActive)
        {
            int idx = glStart + glPos;
            if (idx >= glSize) idx -= glSize;
            const float fade = juce::jlimit (0.0f, 1.0f,
                                 juce::jmin ((float) glPos / 32.0f, (float) (glLoopLen - glPos) / 32.0f));
            l += fade * (glL[(size_t) idx] - l);
            r += fade * (glR[(size_t) idx] - r);
            if (++glPos >= glLoopLen) glPos = 0;
        }
        if (++glWrite >= glSize) glWrite = 0;

        // underwater / window lowpass, with a slow wobble when Depth is up
        depthPhase += depthInc;
        if (depthPhase > kTwoPi) depthPhase -= kTwoPi;
        cut *= 1.0f + 0.3f * depth * std::sin (depthPhase);
        if (cut < 0.44f * sr)
        {
            lpf.setCutoffFrequency (juce::jmax (60.0f, cut));
            l = lpf.processSample (0, l);
            r = lpf.processSample (1, r);
        }

        L[i] = l;
        R[i] = r;
    }

    // ======================= STAGE B: chorus + EQ ===========================
    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    if (chorusAmt > 0.005f)
    {
        chorus.setRate (0.6f + 1.2f * chorusAmt);
        chorus.setDepth (0.25f + 0.5f * chorusAmt);
        chorus.setCentreDelay (7.0f + 5.0f * chorusAmt);
        chorus.setFeedback (0.0f);
        chorus.setMix (0.15f + 0.5f * chorusAmt);
        chorus.process (ctx);
    }

    const float trunkAmt = sTrunk.skip (n);
    const float doorAmt  = sDoor.skip (n);

    // trunk open = subs: +9 dB low shelf on top of the LOW knob
    *lowShelf.state  = *IIRCoefs::makeLowShelf  (sampleRate, 100.0f,  0.7f, juce::Decibels::decibelsToGain (lowDb + 9.0f * trunkAmt));
    *midPeak.state   = *IIRCoefs::makePeakFilter(sampleRate, 3000.0f, 0.9f, juce::Decibels::decibelsToGain (midDb));
    *highShelf.state = *IIRCoefs::makeHighShelf (sampleRate, 9000.0f, 0.7f, juce::Decibels::decibelsToGain (highDb));
    lowShelf.process (ctx);
    midPeak.process (ctx);
    highShelf.process (ctx);

    // ======================= STAGE C: ping-pong echo + time-warp delay ======
    const float warpInc = kTwoPi * 0.15f / sr;
    for (int i = 0; i < n; ++i)
    {
        const float tSamples = sTime.getNextValue() * 0.001f * sr;
        const float e = sEcho.getNextValue();
        const float w = sWarp.getNextValue();
        float l = L[i], r = R[i];

        // echo (ping-pong, darker with every repeat)
        const float dL = echoDelay.popSample (0, tSamples);
        const float dR = echoDelay.popSample (1, tSamples);
        echoLpL += 0.4f * (dL - echoLpL);
        echoLpR += 0.4f * (dR - echoLpR);
        const float fb = 0.25f + 0.5f * e;
        echoDelay.pushSample (0, l + fb * echoLpR);
        echoDelay.pushSample (1, r + fb * echoLpL);
        l += e * dL;
        r += e * dR;

        // warp: delay time sweeps back and forth, so repeats swoop up and down in pitch
        warpPhase += warpInc;
        if (warpPhase > kTwoPi) warpPhase -= kTwoPi;
        const float amp = 0.05f + 0.20f * w;
        const float dsL = (0.30f + amp * std::sin (warpPhase)) * sr;
        const float dsR = (0.30f + amp * std::sin (warpPhase + 1.57f)) * sr;
        const float wL = warpDelay.popSample (0, dsL);
        const float wR = warpDelay.popSample (1, dsR);
        warpLpL += 0.3f * (wL - warpLpL);
        warpLpR += 0.3f * (wR - warpLpR);
        const float wfb = 0.15f + 0.5f * w;
        warpDelay.pushSample (0, std::tanh (l + wfb * warpLpL));
        warpDelay.pushSample (1, std::tanh (r + wfb * warpLpR));
        l += 0.9f * w * wL;
        r += 0.9f * w * wR;

        L[i] = l;
        R[i] = r;
    }

    // ======================= STAGE D: reverb (doors open = bigger room) =====
    {
        juce::Reverb::Parameters rp;
        rp.roomSize   = juce::jlimit (0.0f, 0.98f, 0.45f + 0.4f * verb + 0.15f * doorAmt);
        rp.damping    = 0.55f - 0.25f * doorAmt;
        rp.wetLevel   = verb * 0.33f;
        rp.dryLevel   = 0.5f;
        rp.width      = 1.0f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);
        reverb.processStereo (L, R, n);
    }

    // ======================= STAGE E: width, output, dry/wet ================
    const float width = 1.0f + 0.7f * doorAmt;
    const float* dryL = dryBuffer.getReadPointer (0);
    const float* dryR = dryBuffer.getReadPointer (1);
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (L[i] + R[i]);
        const float s = 0.5f * (L[i] - R[i]) * width;
        const float l = m + s;
        const float r = m - s;

        const float mx = sMix.getNextValue();
        const float g  = sOut.getNextValue();
        L[i] = juce::jlimit (-2.0f, 2.0f, (dryL[i] * (1.0f - mx) + l * mx) * g);
        R[i] = juce::jlimit (-2.0f, 2.0f, (dryR[i] * (1.0f - mx) + r * mx) * g);
    }
}

//==============================================================================
juce::AudioProcessorEditor* NightdriveProcessor::createEditor()
{
    return new NightdriveEditor (*this);
}

void NightdriveProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void NightdriveProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NightdriveProcessor();
}
