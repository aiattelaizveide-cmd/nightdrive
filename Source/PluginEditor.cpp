#include "PluginEditor.h"

namespace
{
    using juce::Colour;
    namespace Colours = juce::Colours;
    using juce::Point;
    using juce::Rectangle;

    constexpr float kPi = juce::MathConstants<float>::pi;

    // Monospace "camcorder OSD" look. Swap in a real pixel font later by loading
    // one from BinaryData and returning juce::Font (juce::FontOptions (typeface)).
    juce::Font osdFont (float height)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                              height, juce::Font::bold));
    }

    float smooth (float x) { x = juce::jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); }

    void approach (float& v, float target, float step)
    {
        v += juce::jlimit (-step, step, target - v);
    }

    // Clickable zones, in car-local coordinates (car is 640 x 170)
    const Rectangle<float> kWindowZone (224.0f, 28.0f, 214.0f, 30.0f);
    const Rectangle<float> kDoorZone   (220.0f, 58.0f, 220.0f, 66.0f);
    const Rectangle<float> kTrunkZone  (500.0f, 30.0f, 140.0f, 96.0f);
}

//==============================================================================
//  GAUGE
//==============================================================================
GaugeKnob::GaugeKnob (const juce::String& labelText, Colour accentColour)
    : label (labelText), accent (accentColour)
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setRotaryParameters (kPi * 1.25f, kPi * 2.75f, true);
    setMouseDragSensitivity (220);
}

void GaugeKnob::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const float side = juce::jmin (area.getWidth(), area.getHeight());
    auto sq = area.withSizeKeepingCentre (side, side).reduced (side * 0.09f);
    const auto c = sq.getCentre();
    const float r = sq.getWidth() * 0.5f;

    const float startA = kPi * 1.25f, endA = kPi * 2.75f;
    const float prop = (float) valueToProportionOfLength (getValue());
    auto pt = [&] (float a, float rad) { return Point<float> (c.x + rad * std::sin (a), c.y - rad * std::cos (a)); };

    // backlight glow that breathes with the bass
    {
        juce::ColourGradient glow (accent.withAlpha (0.22f + 0.40f * pulse + (hover ? 0.12f : 0.0f)), c,
                                   accent.withAlpha (0.0f), c.translated (r * 1.3f, 0.0f), true);
        g.setGradientFill (glow);
        g.fillEllipse (c.x - r * 1.3f, c.y - r * 1.3f, r * 2.6f, r * 2.6f);
    }

    // chrome-black bezel
    g.setGradientFill (juce::ColourGradient (Colour (0xff4a505c), c.x - r * 0.7f, c.y - r * 0.8f,
                                             Colour (0xff050608), c.x + r * 0.7f, c.y + r * 0.9f, false));
    g.fillEllipse (sq);
    g.setColour (Colour (0xff07080b));
    g.fillEllipse (sq.reduced (r * 0.07f));

    // gauge face
    auto face = sq.reduced (r * 0.14f);
    {
        juce::ColourGradient fg (Colour (0xff02040a), c, accent.darker (0.55f).withAlpha (0.95f),
                                 c.translated (r * 0.86f, 0.0f), true);
        g.setGradientFill (fg);
        g.fillEllipse (face);
    }

    // ticks (last stretch is the red zone)
    for (int i = 0; i <= 20; ++i)
    {
        const float a = startA + (endA - startA) * (float) i / 20.0f;
        const bool major = (i % 5 == 0);
        const float len = major ? r * 0.16f : r * 0.08f;
        const bool red = i >= 17;
        g.setColour (red ? Colour (0xffff3030) : Colours::white.withAlpha (major ? 0.9f : 0.5f));
        g.drawLine (juce::Line<float> (pt (a, r * 0.80f), pt (a, r * 0.80f - len)), major ? 1.8f : 1.0f);
    }

    // label + value
    g.setColour (Colours::white.withAlpha (0.92f));
    g.setFont (osdFont (juce::jmax (9.0f, r * 0.19f)));
    g.drawText (label, Rectangle<float> (c.x - r * 0.6f, c.y + r * 0.30f, r * 1.2f, r * 0.24f),
                juce::Justification::centred, false);
    g.setColour (accent.brighter (0.6f).withAlpha (isMouseButtonDown() ? 1.0f : 0.8f));
    g.setFont (osdFont (juce::jmax (8.0f, r * 0.16f)));
    g.drawText (getTextFromValue (getValue()),
                Rectangle<float> (c.x - r * 0.6f, c.y + r * 0.54f, r * 1.2f, r * 0.2f),
                juce::Justification::centred, false);

    // needle with glow
    const float a = startA + prop * (endA - startA);
    const auto tip = pt (a, r * 0.74f), tail = pt (a + kPi, r * 0.14f);
    g.setColour (Colour (0xffff4b1f).withAlpha (0.28f));
    g.drawLine (juce::Line<float> (tail, tip), 5.5f);
    g.setColour (Colour (0xffff5a28));
    g.drawLine (juce::Line<float> (tail, tip), 2.2f);
    g.setColour (Colour (0xff15171c));
    g.fillEllipse (c.x - r * 0.10f, c.y - r * 0.10f, r * 0.20f, r * 0.20f);
    g.setColour (Colour (0xffff5a28));
    g.fillEllipse (c.x - r * 0.04f, c.y - r * 0.04f, r * 0.08f, r * 0.08f);

    // glass reflection
    g.setGradientFill (juce::ColourGradient (Colours::white.withAlpha (0.13f), c.x, c.y - r * 0.85f,
                                             Colours::white.withAlpha (0.0f), c.x, c.y - r * 0.05f, false));
    g.fillEllipse (c.x - r * 0.62f, c.y - r * 0.80f, r * 1.24f, r * 0.75f);
}

//==============================================================================
//  CAR SCENE
//==============================================================================
CarScene::CarScene (juce::AudioProcessorValueTreeState& state) : apvts (state)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);

    // distant shop lights on the horizon
    juce::Random r (7);
    const Colour palette[] { Colour (0xffffb066), Colour (0xffff4b6e), Colour (0xff6fa8ff),
                             Colour (0xfffff2c0), Colour (0xffb06bff) };
    for (int i = 0; i < 46; ++i)
        horizonDots.push_back ({ r.nextFloat(), 6.0f + r.nextFloat() * 10.0f, palette[r.nextInt (5)] });

    // film grain tile
    grain = juce::Image (juce::Image::ARGB, 256, 256, true);
    juce::Image::BitmapData bd (grain, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < 256; ++y)
        for (int x = 0; x < 256; ++x)
        {
            const auto v = (juce::uint8) rng.nextInt (256);
            bd.setPixelColour (x, y, Colour::fromRGBA (v, v, v, (juce::uint8) rng.nextInt (70)));
        }
}

void CarScene::resized()
{
    const float W = (float) getWidth(), H = (float) getHeight();
    if (W < 10 || H < 10) return;

    groundY = H * 0.80f;
    const float s = juce::jmin (W * 0.60f / 640.0f, H * 0.58f / 170.0f);
    carToScene = juce::AffineTransform::scale (s).translated (W * 0.5f - 320.0f * s, groundY - 170.0f * s);

    // scanlines
    scanlines = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
    {
        juce::Graphics ig (scanlines);
        ig.setColour (Colours::black.withAlpha (0.22f));
        for (int y = 0; y < getHeight(); y += 3)
            ig.fillRect (0, y, getWidth(), 1);
    }

    // vignette
    vignette = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
    {
        juce::Graphics ig (vignette);
        juce::ColourGradient vg (Colours::transparentBlack, W * 0.5f, H * 0.5f,
                                 Colours::black.withAlpha (0.78f), 0.0f, 0.0f, true);
        vg.addColour (0.55, Colours::transparentBlack);
        ig.setGradientFill (vg);
        ig.fillAll();
    }
}

void CarScene::tick (float dt, float bassLevel)
{
    bass = bassLevel;
    time += dt;
    approach (winAmt,   param ("windowsUp") > 0.5f ? 1.0f : 0.0f, dt * 3.5f);
    approach (doorAmt,  param ("doors")     > 0.5f ? 1.0f : 0.0f, dt * 2.2f);
    approach (trunkAmt, param ("trunk")     > 0.5f ? 1.0f : 0.0f, dt * 4.0f);

    shakeX = (rng.nextFloat() - 0.5f) * 2.0f * bass * 4.0f;
    shakeY = (rng.nextFloat() - 0.5f) * 2.0f * bass * 2.0f;
    wheelAngle += dt * (0.5f + bass * 16.0f);
    repaint();
}

CarScene::Hot CarScene::hitTest (Point<float> p) const
{
    const auto lp = p.transformedBy (carToScene.inverted());
    if (kWindowZone.contains (lp)) return Hot::windows;
    if (kDoorZone.contains (lp))   return Hot::doors;
    if (kTrunkZone.contains (lp))  return Hot::trunk;
    return Hot::none;
}

void CarScene::toggleParam (const char* id)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
}

void CarScene::mouseDown (const juce::MouseEvent& e)
{
    switch (hitTest (e.position))
    {
        case Hot::windows: toggleParam ("windowsUp"); break;
        case Hot::doors:   toggleParam ("doors");     break;
        case Hot::trunk:   toggleParam ("trunk");     break;
        default: break;
    }
}

void CarScene::mouseMove (const juce::MouseEvent& e)
{
    hot = hitTest (e.position);
    setMouseCursor (hot == Hot::none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
}

void CarScene::mouseExit (const juce::MouseEvent&) { hot = Hot::none; }

//------------------------------------------------------------------------------
void CarScene::drawStarlight (juce::Graphics& g, Point<float> p, float size, float flicker)
{
    juce::ColourGradient halo (Colours::white.withAlpha (0.95f), p, Colours::transparentBlack,
                               p.translated (size * flicker, 0.0f), true);
    halo.addColour (0.10, Colours::white.withAlpha (0.85f));
    halo.addColour (0.35, Colour (0xff9fb8ff).withAlpha (0.22f));
    g.setGradientFill (halo);
    g.fillEllipse (p.x - size * flicker, p.y - size * flicker, size * 2.0f * flicker, size * 2.0f * flicker);

    // diagonal diffraction rays like the camcorder shot
    for (int k = 0; k < 2; ++k)
    {
        const float ang = 0.55f + (float) k * (kPi * 0.5f);
        const float len = size * (k == 0 ? 3.4f : 2.2f) * flicker;
        const Point<float> d (std::cos (ang) * len, std::sin (ang) * len);
        for (int sgn = -1; sgn <= 1; sgn += 2)
        {
            g.setGradientFill (juce::ColourGradient (Colour (0xffcfe0ff).withAlpha (0.55f), p,
                                                     Colours::transparentBlack, p + d * (float) sgn, false));
            g.drawLine (juce::Line<float> (p, p + d * (float) sgn), 1.6f);
        }
    }
}

//------------------------------------------------------------------------------
void CarScene::drawCar (juce::Graphics& g)
{
    const float pump = bass;
    const float wA = smooth (winAmt), dA = smooth (doorAmt), tA = smooth (trunkAmt);

    // blue floor-LED underglow
    {
        juce::ColourGradient ug (Colour (0xff2f6bff).withAlpha (0.35f + 0.5f * pump), 320.0f, 168.0f,
                                 Colours::transparentBlack, 320.0f + 340.0f, 168.0f, true);
        g.setGradientFill (ug);
        g.fillEllipse (-20.0f, 150.0f, 680.0f, 40.0f);
    }

    // body
    juce::Path body;
    body.startNewSubPath (10.0f, 122.0f);
    body.lineTo (5.0f, 96.0f);
    body.lineTo (18.0f, 82.0f);
    body.lineTo (150.0f, 66.0f);
    body.lineTo (222.0f, 22.0f);
    body.lineTo (432.0f, 20.0f);
    body.lineTo (500.0f, 56.0f);
    body.lineTo (626.0f, 58.0f);
    body.lineTo (634.0f, 86.0f);
    body.lineTo (632.0f, 122.0f);
    body.closeSubPath();
    auto bodyR = body.createPathWithRoundedCorners (10.0f);

    g.setGradientFill (juce::ColourGradient (Colour (0xff23262f), 0.0f, 20.0f, Colour (0xff050608), 0.0f, 124.0f, false));
    g.fillPath (bodyR);
    g.setColour (Colour (0xff6f8cc8).withAlpha (0.45f));
    g.strokePath (bodyR, juce::PathStrokeType (1.2f));
    // chrome beltline strip
    g.setColour (Colours::white.withAlpha (0.22f));
    g.drawLine (22.0f, 82.0f, 630.0f, 80.0f, 1.2f);

    // lit cabin interior (seen through the windows)
    auto drawInterior = [&] (Rectangle<float> r, float alpha)
    {
        g.setGradientFill (juce::ColourGradient (Colour (0xff0a1d5c).withAlpha (alpha), r.getX(), r.getY(),
                                                 Colour (0xff1a46d8).withAlpha (alpha), r.getX(), r.getBottom(), false));
        g.fillRect (r);
    };

    // doors
    auto drawDoor = [&] (float hx, float w)
    {
        // doorway (interior) shows when the door swings open
        if (dA > 0.02f)
        {
            drawInterior (Rectangle<float> (hx, 28.0f, w, 96.0f), dA);
            g.setColour (Colour (0xff5aa0ff).withAlpha (0.8f * dA));        // pedal / floor glow
            g.fillRect (hx + 10.0f, 116.0f, w - 20.0f, 4.0f);
        }

        g.saveState();
        const float c = 1.0f - 0.60f * dA;
        auto t = juce::AffineTransform::translation (-hx, 0.0f)
                     .followedBy (juce::AffineTransform::scale (c, 1.0f))
                     .followedBy (juce::AffineTransform::shear (0.0f, 0.16f * dA))
                     .followedBy (juce::AffineTransform::translation (hx, 0.0f));
        g.addTransform (t);

        // door skin
        g.setGradientFill (juce::ColourGradient (Colour (0xff1d2028), 0.0f, 58.0f, Colour (0xff060709), 0.0f, 124.0f, false));
        g.fillRoundedRectangle (hx, 56.0f, w, 68.0f, 5.0f);
        g.setColour (Colour (0xff0a0b0e));
        g.fillRect (hx, 28.0f, w, 30.0f);                                    // window frame
        // window opening: interior + glass that slides up/down
        drawInterior (Rectangle<float> (hx + 5.0f, 30.0f, w - 10.0f, 26.0f), 1.0f);
        const float glassTop = 30.0f + (1.0f - wA) * 26.0f;
        if (wA > 0.01f)
        {
            Rectangle<float> glass (hx + 5.0f, glassTop, w - 10.0f, 56.0f - glassTop);
            g.setColour (Colour (0xff0b1426).withAlpha (0.86f));
            g.fillRect (glass);
            g.setColour (Colours::white.withAlpha (0.10f));
            juce::Path streak;
            streak.addQuadrilateral (glass.getX() + 12.0f, glass.getBottom(), glass.getX() + 26.0f, glass.getBottom(),
                                     glass.getX() + 46.0f, glass.getY(), glass.getX() + 32.0f, glass.getY());
            g.fillPath (streak);
        }
        g.setColour (Colours::white.withAlpha (0.6f));                       // handle
        g.fillRoundedRectangle (hx + w - 26.0f, 64.0f, 16.0f, 3.5f, 1.5f);
        g.setColour (Colour (0xff6f8cc8).withAlpha (0.4f));
        g.drawRoundedRectangle (hx, 28.0f, w, 96.0f, 5.0f, 1.0f);
        g.restoreState();
    };
    drawDoor (220.0f, 108.0f);
    drawDoor (332.0f, 108.0f);

    // trunk: cutaway with two subs, lid hinged at the back window
    if (tA > 0.02f)
    {
        Rectangle<float> cav (503.0f, 52.0f, 126.0f, 68.0f);
        g.setGradientFill (juce::ColourGradient (Colour (0xff04060c), cav.getX(), cav.getY(),
                                                 Colour (0xff0b1c52), cav.getX(), cav.getBottom(), false));
        g.fillRoundedRectangle (cav, 5.0f);
        g.setColour (Colour (0xff2f6bff).withAlpha (0.25f + 0.55f * pump));
        g.drawRoundedRectangle (cav, 5.0f, 1.5f);

        for (float sx : { 540.0f, 592.0f })
        {
            const float cy = 90.0f, R0 = 22.0f;
            g.setColour (Colour (0xff2f6bff).withAlpha ((0.2f + 0.7f * pump) * tA));   // pumping glow ring
            g.fillEllipse (sx - R0 - 4.0f, cy - R0 - 4.0f, (R0 + 4.0f) * 2.0f, (R0 + 4.0f) * 2.0f);
            g.setColour (Colour (0xff3a3f4a));
            g.fillEllipse (sx - R0, cy - R0, R0 * 2.0f, R0 * 2.0f);
            const float cone = 17.0f - pump * 3.0f;
            g.setGradientFill (juce::ColourGradient (Colour (0xff23262f), sx - cone, cy - cone,
                                                     Colour (0xff030304), sx + cone, cy + cone, false));
            g.fillEllipse (sx - cone, cy - cone, cone * 2.0f, cone * 2.0f);
            const float cap = 6.0f + pump * 2.0f;
            g.setColour (Colour (0xff7d8696));
            g.fillEllipse (sx - cap, cy - cap, cap * 2.0f, cap * 2.0f);
        }
    }
    {
        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (-tA * 0.95f, 500.0f, 56.0f));
        juce::Path lid;
        lid.addQuadrilateral (500.0f, 52.0f, 630.0f, 58.0f, 633.0f, 68.0f, 500.0f, 62.0f);
        g.setGradientFill (juce::ColourGradient (Colour (0xff2a2d36), 0.0f, 52.0f, Colour (0xff0b0c10), 0.0f, 66.0f, false));
        g.fillPath (lid);
        g.setColour (Colour (0xff6f8cc8).withAlpha (0.45f));
        g.strokePath (lid, juce::PathStrokeType (1.0f));
        g.restoreState();
    }

    // wheels
    for (float wx : { 125.0f, 520.0f })
    {
        const float wy = 134.0f;
        g.setColour (Colour (0xff020203));
        g.fillEllipse (wx - 43.0f, wy - 43.0f, 86.0f, 86.0f);                 // arch shadow
        g.setColour (Colour (0xff0a0a0c));
        g.fillEllipse (wx - 36.0f, wy - 36.0f, 72.0f, 72.0f);                 // tyre
        g.setGradientFill (juce::ColourGradient (Colour (0xffe8eef8), wx - 20.0f, wy - 22.0f,
                                                 Colour (0xff4a5160), wx + 20.0f, wy + 22.0f, false));
        g.fillEllipse (wx - 26.0f, wy - 26.0f, 52.0f, 52.0f);                 // chrome rim
        g.setColour (Colour (0xff101218));
        g.fillEllipse (wx - 19.0f, wy - 19.0f, 38.0f, 38.0f);
        for (int k = 0; k < 5; ++k)                                           // spinning spokes
        {
            const float a = wheelAngle + (float) k * kPi * 2.0f / 5.0f;
            g.setColour (Colour (0xffdfe6f2));
            g.drawLine (wx, wy, wx + std::cos (a) * 24.0f, wy + std::sin (a) * 24.0f, 3.4f);
        }
        g.setColour (Colour (0xff15171c));
        g.fillEllipse (wx - 6.0f, wy - 6.0f, 12.0f, 12.0f);
    }

    // tail light (rear is on the right) + headlight
    {
        const float a = 0.30f + 0.65f * pump;
        g.setGradientFill (juce::ColourGradient (Colour (0xffff2a2a).withAlpha (a), 623.0f, 80.0f,
                                                 Colours::transparentBlack, 623.0f + 34.0f, 80.0f, true));
        g.fillEllipse (589.0f, 46.0f, 68.0f, 68.0f);
        g.setColour (Colour (0xffd01818));
        g.fillRoundedRectangle (613.0f, 68.0f, 18.0f, 22.0f, 3.0f);

        g.setColour (Colour (0xffbfd8ff).withAlpha (0.8f));
        g.fillRoundedRectangle (6.0f, 90.0f, 16.0f, 7.0f, 2.0f);
    }
}

//------------------------------------------------------------------------------
void CarScene::drawOSD (juce::Graphics& g)
{
    const float W = (float) getWidth(), H = (float) getHeight();
    const float glitch = param ("glitch");
    const float jitterX = (rng.nextFloat() < glitch * 0.25f) ? (rng.nextFloat() - 0.5f) * glitch * 14.0f : 0.0f;
    const float fs = juce::jlimit (14.0f, 34.0f, H * 0.075f);

    auto osdText = [&] (const juce::String& s, float x, float y, float w)
    {
        g.setFont (osdFont (fs));
        g.setColour (Colour (0xffff2a2a).withAlpha (0.55f));
        g.drawText (s, juce::roundToInt (x - 2 + jitterX), juce::roundToInt (y), juce::roundToInt (w), juce::roundToInt (fs * 1.2f),
                    juce::Justification::left, false);
        g.setColour (Colour (0xff22e0ff).withAlpha (0.55f));
        g.drawText (s, juce::roundToInt (x + 2 + jitterX), juce::roundToInt (y), juce::roundToInt (w), juce::roundToInt (fs * 1.2f),
                    juce::Justification::left, false);
        g.setColour (Colours::white.withAlpha (0.95f));
        g.drawText (s, juce::roundToInt (x + jitterX), juce::roundToInt (y), juce::roundToInt (w), juce::roundToInt (fs * 1.2f),
                    juce::Justification::left, false);
    };

    // timestamp, copied from the reference. Change these strings to show a preset name.
    osdText ("DEC 14 2003", 22.0f, H - fs * 2.7f, W * 0.5f);
    osdText ("11:47 PM",    22.0f, H - fs * 1.5f, W * 0.5f);

    // PLAY indicator
    {
        juce::Path tri;
        tri.addTriangle (22.0f, 22.0f, 22.0f, 22.0f + fs * 0.8f, 22.0f + fs * 0.7f, 22.0f + fs * 0.4f);
        g.setColour (Colours::white.withAlpha (0.95f));
        g.fillPath (tri);
        osdText ("PLAY", 22.0f + fs, 18.0f, W * 0.3f);
    }

    g.setFont (osdFont (11.0f));
    g.setColour (Colours::white.withAlpha (0.45f));
    g.drawText ("CLICK THE CAR: WINDOWS / DOORS / TRUNK", getLocalBounds().reduced (14, 10),
                juce::Justification::bottomRight, false);
}

//------------------------------------------------------------------------------
void CarScene::paint (juce::Graphics& g)
{
    const float W = (float) getWidth(), H = (float) getHeight();
    const float warp = param ("warp");

    // sky and wet asphalt
    g.setGradientFill (juce::ColourGradient (Colour (0xff000000), 0.0f, 0.0f, Colour (0xff0a0f20), 0.0f, groundY, false));
    g.fillRect (0.0f, 0.0f, W, groundY);
    g.setGradientFill (juce::ColourGradient (Colour (0xff0d1019), 0.0f, groundY, Colour (0xff020305), 0.0f, H, false));
    g.fillRect (0.0f, groundY, W, H - groundY);

    // distant plaza lights
    for (auto& d : horizonDots)
    {
        const float x = d.x * W, y = groundY - d.y;
        g.setColour (d.c.withAlpha (0.22f));
        g.fillEllipse (x - 4.0f, y - 3.0f, 9.0f, 6.0f);
        g.setColour (d.c.withAlpha (0.95f));
        g.fillRect (x, y, 2.0f, 1.5f);
    }

    // parking lines
    g.setColour (Colours::white.withAlpha (0.10f));
    for (float f : { 0.06f, 0.20f, 0.80f, 0.94f })
        g.drawLine (W * f, groundY + 4.0f, W * (f < 0.5f ? f - 0.10f : f + 0.10f), H, 2.0f);

    // streetlight poles + starburst lamps
    const float flick = 1.0f + 0.12f * bass + 0.02f * std::sin (time * 37.0f);
    for (float fx : { 0.10f, 0.90f })
    {
        const float x = W * fx, lampY = H * 0.17f;
        g.setColour (Colour (0xff7b8190).withAlpha (0.65f));
        g.fillRect (x - 1.5f, lampY, 3.0f, groundY - lampY - 4.0f);
        g.setColour (Colour (0xff4a4e58));
        g.fillRect (x - 8.0f, groundY - 14.0f, 16.0f, 14.0f);
        drawStarlight (g, { x, lampY }, H * 0.045f, flick);
    }

    const auto xf = carToScene.followedBy (juce::AffineTransform::translation (shakeX, shakeY));

    // wet-lot reflection
    g.saveState();
    g.reduceClipRegion (0, (int) groundY, getWidth(), getHeight() - (int) groundY);
    g.beginTransparencyLayer (0.20f);
    g.addTransform (xf.followedBy (juce::AffineTransform::scale (1.0f, -0.6f, 0.0f, groundY)));
    drawCar (g);
    g.endTransparencyLayer();
    g.restoreState();
    g.setGradientFill (juce::ColourGradient (Colour (0xff0d1019).withAlpha (0.0f), 0.0f, groundY,
                                             Colour (0xff020305).withAlpha (0.94f), 0.0f, groundY + (H - groundY) * 0.75f, false));
    g.fillRect (0.0f, groundY, W, H - groundY);

    // the car itself
    g.saveState();
    g.addTransform (xf);
    drawCar (g);
    g.restoreState();

    // hover outline for the clickable zone
    if (hot != Hot::none)
    {
        const auto zone = hot == Hot::windows ? kWindowZone : hot == Hot::doors ? kDoorZone : kTrunkZone;
        juce::Path p;
        p.addRoundedRectangle (zone, 4.0f);
        g.setColour (Colour (0xff4aa8ff).withAlpha (0.55f + 0.2f * std::sin (time * 7.0f)));
        g.strokePath (p, juce::PathStrokeType (1.8f), xf);
    }

    // VHS finish: grain, scanlines, tracking band, vignette, OSD
    g.setTiledImageFill (grain, rng.nextInt (256), rng.nextInt (256), 0.16f);
    g.fillRect (getLocalBounds());
    if (scanlines.isValid()) g.drawImageAt (scanlines, 0, 0);

    const float bandY = std::fmod (time * 90.0f, H + 80.0f) - 40.0f;
    g.setColour (Colours::white.withAlpha (0.04f + 0.18f * warp));
    g.fillRect (0.0f, bandY, W, 6.0f + 14.0f * warp);

    if (vignette.isValid()) g.drawImageAt (vignette, 0, 0);
    drawOSD (g);
}

//==============================================================================
//  EDITOR
//==============================================================================
namespace
{
    enum class Fmt { percent, millis, decibels };
    struct GaugeSpec { const char* id; const char* label; juce::uint32 accent; Fmt fmt; };

    const GaugeSpec kSpecs[] =
    {
        { "depth",  "DEPTH",  0xff2f8cff, Fmt::percent  },
        { "drive",  "DRIVE",  0xffff3b30, Fmt::percent  },
        { "crush",  "CRUSH",  0xffff7a1a, Fmt::percent  },
        { "chorus", "CHORUS", 0xff3fd0ff, Fmt::percent  },
        { "echo",   "ECHO",   0xff4d6bff, Fmt::percent  },
        { "time",   "TIME",   0xff4d6bff, Fmt::millis   },
        { "warp",   "WARP",   0xffb04dff, Fmt::percent  },
        { "glitch", "GLITCH", 0xffff2d6f, Fmt::percent  },
        { "verb",   "VERB",   0xff2fe0c8, Fmt::percent  },
        { "low",    "LOW",    0xff3d7bff, Fmt::decibels },
        { "mid",    "MID",    0xff3d7bff, Fmt::decibels },
        { "high",   "HIGH",   0xff3d7bff, Fmt::decibels },
        { "out",    "OUT",    0xffdadde6, Fmt::decibels },
        { "mix",    "MIX",    0xff2f8cff, Fmt::percent  },
    };
    constexpr int kCols = 7;
}

NightdriveEditor::NightdriveEditor (NightdriveProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p), scene (p.apvts)
{
    addAndMakeVisible (scene);

    for (const auto& spec : kSpecs)
    {
        auto gauge = std::make_unique<Gauge>();
        gauge->knob = std::make_unique<GaugeKnob> (spec.label, Colour (spec.accent));
        gauge->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                                proc.apvts, spec.id, *gauge->knob);

        // set after the attachment, which installs its own text formatting
        switch (spec.fmt)
        {
            case Fmt::percent:
                gauge->knob->textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
                break;
            case Fmt::millis:
                gauge->knob->textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " ms"; };
                break;
            case Fmt::decibels:
                gauge->knob->textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB"; };
                break;
        }
        gauge->knob->updateText();

        if (auto* param = proc.apvts.getParameter (spec.id))
            gauge->knob->setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

        addAndMakeVisible (*gauge->knob);
        gauges.push_back (std::move (gauge));
    }

    setResizable (true, true);
    setResizeLimits (700, 455, 1600, 1040);
    getConstrainer()->setFixedAspectRatio (1000.0 / 650.0);
    setSize (1000, 650);

    startTimerHz (60);
}

NightdriveEditor::~NightdriveEditor()
{
    stopTimer();
}

void NightdriveEditor::timerCallback()
{
    const float raw = proc.bassLevel.load();
    smoothBass = raw > smoothBass ? raw : smoothBass * 0.88f + raw * 0.12f;

    scene.tick (1.0f / 60.0f, smoothBass);

    ++frame;
    for (auto& g : gauges)
    {
        g->knob->setPulse (smoothBass);
        if ((frame & 1) == 0)
            g->knob->repaint();
    }
}

void NightdriveEditor::paint (juce::Graphics& g)
{
    // dashboard
    g.setGradientFill (juce::ColourGradient (Colour (0xff07090f), 0.0f, 0.0f, Colour (0xff020306), 0.0f, (float) getHeight(), false));
    g.fillAll();

    // faint carbon-weave diagonals
    g.setColour (Colours::white.withAlpha (0.018f));
    for (int x = -getHeight(); x < getWidth(); x += 6)
        g.drawLine ((float) x, (float) getHeight(), (float) x + (float) getHeight(), 0.0f, 1.0f);

    // blue seam under the windshield
    const float seamY = (float) getHeight() * 0.54f;
    g.setGradientFill (juce::ColourGradient (Colours::transparentBlack, 0.0f, seamY,
                                             Colour (0xff2f6bff).withAlpha (0.8f), (float) getWidth() * 0.5f, seamY, false));
    g.fillRect (0.0f, seamY - 1.0f, (float) getWidth() * 0.5f, 2.0f);
    g.setGradientFill (juce::ColourGradient (Colour (0xff2f6bff).withAlpha (0.8f), (float) getWidth() * 0.5f, seamY,
                                             Colours::transparentBlack, (float) getWidth(), seamY, false));
    g.fillRect ((float) getWidth() * 0.5f, seamY - 1.0f, (float) getWidth() * 0.5f, 2.0f);
}

void NightdriveEditor::resized()
{
    auto area = getLocalBounds();
    scene.setBounds (area.removeFromTop (juce::roundToInt ((float) getHeight() * 0.54f)));

    area.reduce (4, 4);
    const int rows = ((int) gauges.size() + kCols - 1) / kCols;
    const int cellW = area.getWidth() / kCols;
    const int cellH = area.getHeight() / rows;

    for (size_t i = 0; i < gauges.size(); ++i)
    {
        const int col = (int) i % kCols, row = (int) i / kCols;
        gauges[i]->knob->setBounds (area.getX() + col * cellW, area.getY() + row * cellH, cellW, cellH);
    }
}
