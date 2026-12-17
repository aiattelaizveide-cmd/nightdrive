#pragma once
#include "PluginProcessor.h"

//==============================================================================
// A rotary slider drawn as a backlit drift-car gauge pod.
class GaugeKnob : public juce::Slider
{
public:
    GaugeKnob (const juce::String& labelText, juce::Colour accentColour);

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }

    void setPulse (float p) { pulse = p; }

private:
    juce::String label;
    juce::Colour accent;
    float pulse = 0.0f;
    bool hover = false;
};

//==============================================================================
// The night parking lot + car. Everything is drawn in code as a placeholder:
// swap drawCar() for your own PNG layers later.
class CarScene : public juce::Component
{
public:
    explicit CarScene (juce::AudioProcessorValueTreeState& state);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    void tick (float dt, float bass);

private:
    enum class Hot { none, windows, doors, trunk };

    Hot hitTest (juce::Point<float> p) const;
    void toggleParam (const char* id);
    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    void drawCar (juce::Graphics&);
    void drawStarlight (juce::Graphics&, juce::Point<float> p, float size, float flicker);
    void drawOSD (juce::Graphics&);

    juce::AudioProcessorValueTreeState& apvts;

    float winAmt = 0, doorAmt = 0, trunkAmt = 0;
    float bass = 0, shakeX = 0, shakeY = 0, wheelAngle = 0, time = 0;
    Hot hot = Hot::none;

    float groundY = 0;
    juce::AffineTransform carToScene;

    struct Dot { float x, y; juce::Colour c; };
    std::vector<Dot> horizonDots;

    juce::Image grain, scanlines, vignette;
    juce::Random rng;
};

//==============================================================================
class NightdriveEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NightdriveEditor (NightdriveProcessor&);
    ~NightdriveEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    NightdriveProcessor& proc;
    CarScene scene;

    struct Gauge
    {
        std::unique_ptr<GaugeKnob> knob;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    std::vector<std::unique_ptr<Gauge>> gauges;

    float smoothBass = 0.0f;
    int frame = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NightdriveEditor)
};
