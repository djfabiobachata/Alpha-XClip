#include "Displays.h"

namespace xclip
{
namespace
{
inline float toDb (float lin) noexcept { return lin > 1.0e-6f ? 20.0f * std::log10 (lin) : -120.0f; }

juce::PixelARGB px (juce::Colour c) noexcept
{
    juce::PixelARGB p;
    p.setARGB (255, c.getRed(), c.getGreen(), c.getBlue());
    return p;
}

float physicalScaleOf (const juce::Component& c)
{
    return juce::jmax (1.0f, (float) juce::Component::getApproximateScaleFactorForComponent (&c));
}
} // namespace

//==============================================================================
ScopeDisplay::ScopeDisplay()
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
}

void ScopeDisplay::resized() { rebuild(); }

int ScopeDisplay::levelToPixels (float lin) const noexcept
{
    const float t = juce::jlimit (0.0f, 1.0f, (toDb (lin) - minDb) / (maxDb - minDb));
    return (int) std::lround (t * (float) (imgH / 2 - 1));
}

void ScopeDisplay::rebuild()
{
    physScale = physicalScaleOf (*this);
    imgW = juce::jmax (8, juce::roundToInt ((float) getWidth() * physScale));
    imgH = juce::jmax (8, juce::roundToInt ((float) getHeight() * physScale));
    colsPerFrame = juce::jmax (1, juce::roundToInt (physScale));
    writeX = 0;

    ring = juce::Image (juce::Image::ARGB, imgW, imgH, false, juce::SoftwareImageType());

    // background column with dB grid
    bgColumn.assign ((size_t) imgH, px (colours::lcdBg));
    const int cy = imgH / 2;
    for (float db : { 0.0f, -6.0f, -12.0f, -24.0f, -36.0f })
    {
        const int off = levelToPixels (juce::Decibels::decibelsToGain (db));
        for (int s : { -1, 1 })
        {
            const int y = cy + s * off;
            if (y >= 0 && y < imgH)
                bgColumn[(size_t) y] = px (db == 0.0f ? colours::accentDim.darker (0.3f) : colours::lcdGhost);
        }
    }
    bgColumn[(size_t) cy] = px (colours::lcdGhost.brighter (0.3f));

    outPx = px (colours::accent);
    outByDy.resize ((size_t) (imgH / 2 + 2));
    for (size_t k = 0; k < outByDy.size(); ++k)
        outByDy[k] = px (colours::accentDim.darker (0.4f).interpolatedWith (colours::accent, juce::jlimit (0.0f, 1.0f, 0.25f + 0.75f * (float) k / (float) (imgH / 2))));
    outEdgePx = px (colours::accentHot);
    clipPx = px (juce::Colour (0xfffff0f8));

    {
        juce::Image::BitmapData bd (ring, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < imgH; ++y)
        {
            auto* row = bd.getLinePointer (y);
            for (int x = 0; x < imgW; ++x)
                *reinterpret_cast<juce::PixelARGB*> (row + x * bd.pixelStride) = bgColumn[(size_t) y];
        }
    }
    dirty = true;
}

void ScopeDisplay::pushFrame (const ScopeFrame& f)
{
    if (! ring.isValid()) return;

    const int cy = imgH / 2;
    const int inH = levelToPixels (f.inPeak);
    const int outH = juce::jmin (levelToPixels (f.outPeak), inH);

    for (int k = 0; k < colsPerFrame; ++k)
    {
        juce::Image::BitmapData bd (ring, writeX, 0, 1, imgH, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < imgH; ++y)
        {
            const int dy = std::abs (y - cy);
            juce::PixelARGB p;
            if (f.outPeak > 1.0e-5f && dy <= outH)
                p = dy >= outH - 1 ? outEdgePx : outByDy[(size_t) dy];
            else if (f.inPeak > 1.0e-5f && dy <= inH)
                p = clipPx;
            else
                p = bgColumn[(size_t) y];
            *reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (0, y)) = p;
        }
        writeX = (writeX + 1) % imgW;
    }
    dirty = true;
}

void ScopeDisplay::setThresholdDb (float db)
{
    if (std::abs (db - thresholdDb) > 0.01f)
    {
        thresholdDb = db;
        dirty = true;
    }
}

void ScopeDisplay::flush()
{
    if (dirty)
    {
        dirty = false;
        repaint();
    }
}

void ScopeDisplay::paint (juce::Graphics& g)
{
    if (! ring.isValid()) { g.fillAll (colours::lcdBg); return; }

    {
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) imgW, (float) getHeight() / (float) imgH));
        const int older = imgW - writeX;
        g.drawImage (ring, 0, 0, older, imgH, writeX, 0, older, imgH);
        if (writeX > 0)
            g.drawImage (ring, older, 0, writeX, imgH, 0, 0, writeX, imgH);
    }

    // threshold markers
    const float h = (float) getHeight();
    const float t = juce::jlimit (0.0f, 1.0f, (thresholdDb - minDb) / (maxDb - minDb));
    const float off = t * (h * 0.5f - 1.0f);
    g.setColour (colours::accentHot.withAlpha (0.7f));
    const float dash[] = { 4.0f, 3.0f };
    for (float y : { h * 0.5f - off, h * 0.5f + off })
        g.drawDashedLine ({ 0.0f, y, (float) getWidth(), y }, dash, 2, 1.0f);

    g.setFont (Fonts::lcd (11.0f * juce::jmax (0.8f, h / 170.0f)));
    g.drawText ("THR " + juce::String (thresholdDb, 1), getLocalBounds().reduced (6, 3), juce::Justification::topRight);
}

//==============================================================================
float GainReductionMeter::angleFor (float db) const noexcept
{
    const float t = std::sqrt (juce::jlimit (0.0f, 1.0f, db / 12.0f));
    return juce::degreesToRadians (48.0f - t * 96.0f);
}

void GainReductionMeter::renderFace (float phys)
{
    const int w = juce::roundToInt ((float) getWidth() * phys), h = juce::roundToInt ((float) getHeight() * phys);
    face = juce::Image (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true);
    facePhys = phys;
    juce::Graphics g (face);
    g.addTransform (juce::AffineTransform::scale (phys));

    const float W = (float) getWidth(), H = (float) getHeight(), s = uiScale;
    auto r = juce::Rectangle<float> (0, 0, W, H);
    g.setColour (juce::Colour (0xff0a080b));
    g.fillRoundedRectangle (r, 6.0f * s);
    auto inner = r.reduced (5.0f * s);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b0b24), inner.getCentreX(), inner.getBottom(),
                                             juce::Colour (0xff0d050b), inner.getCentreX(), inner.getY(), true));
    g.fillRoundedRectangle (inner, 4.0f * s);

    const juce::Point<float> pivot (W * 0.5f, H * 0.98f);
    const float radius = H * 0.78f;
    g.setColour (colours::textDim);
    for (float db : { 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 9.0f, 12.0f })
    {
        const float a = angleFor (db);
        const auto p0 = pivot.getPointOnCircumference (radius * 0.90f, a);
        const auto p1 = pivot.getPointOnCircumference (radius, a);
        g.setColour (db >= 6.0f ? colours::accent : colours::text.withAlpha (0.85f));
        g.drawLine ({ p0, p1 }, 1.6f * s);
        const auto pt = pivot.getPointOnCircumference (radius * 1.10f, a);
        g.setFont (Fonts::lcd (11.0f * s));
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (24.0f * s, 12.0f * s).withCentre (pt), juce::Justification::centred);
    }
    juce::Path arc;
    arc.addCentredArc (pivot.x, pivot.y, radius * 0.95f, radius * 0.95f, 0.0f, angleFor (12.0f), angleFor (0.0f), true);
    g.setColour (colours::text.withAlpha (0.5f));
    g.strokePath (arc, juce::PathStrokeType (1.0f * s));
    juce::Path hot;
    hot.addCentredArc (pivot.x, pivot.y, radius * 0.95f, radius * 0.95f, 0.0f, angleFor (12.0f), angleFor (6.0f), true);
    g.setColour (colours::accent);
    g.strokePath (hot, juce::PathStrokeType (3.0f * s));

    g.setColour (colours::textDim);
    g.setFont (Fonts::label (10.5f * s));
    g.drawText ("GAIN REDUCTION  dB", inner.withTrimmedTop (inner.getHeight() * 0.50f).withHeight (14.0f * s),
                juce::Justification::centred);
}

void GainReductionMeter::update (float grDb, float dt)
{
    value = grDb > value ? grDb : juce::jmax (grDb, value - 18.0f * dt);
    const float a = angleFor (value);
    if (std::abs (a - shownAngle) > 0.002f)
    {
        shownAngle = a;
        repaint();
    }
}

void GainReductionMeter::paint (juce::Graphics& g)
{
    const float phys = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! face.isValid() || std::abs (phys - facePhys) > 0.01f)
        renderFace (phys);
    g.drawImage (face, getLocalBounds().toFloat());

    const float W = (float) getWidth(), H = (float) getHeight(), s = uiScale;
    const juce::Point<float> pivot (W * 0.5f, H * 0.98f);
    const auto tip = pivot.getPointOnCircumference (H * 0.86f, angleFor (value));
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawLine ({ pivot.translated (1.5f * s, 1.5f * s), tip.translated (1.5f * s, 1.5f * s) }, 2.2f * s);
    g.setColour (juce::Colour (0xfffff2fa));
    g.drawLine ({ pivot, tip }, 1.8f * s);
    g.setColour (juce::Colour (0xff1a1a1d));
    g.fillEllipse (juce::Rectangle<float> (16.0f * s, 16.0f * s).withCentre (pivot));
}

//==============================================================================
void LoudnessReadout::update (float m, float s, float i)
{
    const int nv[3] = { (int) std::lround (m * 10.0f), (int) std::lround (s * 10.0f), (int) std::lround (i * 10.0f) };
    if (nv[0] != vals[0] || nv[1] != vals[1] || nv[2] != vals[2])
    {
        std::copy (nv, nv + 3, vals);
        repaint();
    }
}

void LoudnessReadout::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f * uiScale);
    drawLcdWindow (g, r, uiScale);
    r = r.reduced (8.0f * uiScale, 4.0f * uiScale);
    const char* names[3] = { "MOMENTARY", "SHORT-TERM", "INTEGRATED" };
    const float rowH = r.getHeight() / 3.0f;
    for (int k = 0; k < 3; ++k)
    {
        auto row = r.withY (r.getY() + rowH * (float) k).withHeight (rowH);
        g.setColour (colours::textDim);
        g.setFont (Fonts::label (11.0f * uiScale));
        g.drawText (names[k], row, juce::Justification::centredLeft);
        g.setFont (Fonts::lcd (juce::jmin (rowH * 0.85f, 19.0f * uiScale)));
        const bool valid = vals[k] > -699;
        const auto txt = valid ? juce::String ((float) vals[k] / 10.0f, 1) : juce::String ("--.-");
        auto valueArea = row.withTrimmedRight (40.0f * uiScale);
        g.setColour (k == 2 ? colours::accentHot : colours::accent);
        g.drawText (txt, valueArea, juce::Justification::centredRight);
        g.setColour (colours::textDim);
        g.setFont (Fonts::label (10.0f * uiScale));
        g.drawText ("LUFS", row.removeFromRight (34.0f * uiScale), juce::Justification::centredRight);
    }
}

//==============================================================================
void PeakMeters::renderStrips (int w, int h, float phys)
{
    const int pw = juce::jmax (1, juce::roundToInt ((float) w * phys)), ph = juce::jmax (1, juce::roundToInt ((float) h * phys));
    litStrip = juce::Image (juce::Image::ARGB, pw, ph, true);
    unlitStrip = juce::Image (juce::Image::ARGB, pw, ph, true);
    juce::Graphics gl (litStrip), gu (unlitStrip);
    const int segs = 40;
    const float segW = (float) pw / (float) segs;
    for (int i = 0; i < segs; ++i)
    {
        const float db = minDb + (-minDb) * ((float) i + 0.5f) / (float) segs;
        juce::Colour c = db > -3.0f ? juce::Colour (0xfffff0f8) : db > -12.0f ? colours::accentHot : colours::accent;
        auto seg = juce::Rectangle<float> ((float) i * segW + 0.5f * phys, 0.0f, segW - 1.5f * phys, (float) ph);
        gl.setColour (c);
        gl.fillRect (seg);
        gu.setColour (colours::lcdGhost);
        gu.fillRect (seg);
    }
    stripsPhys = phys;
}

void PeakMeters::update (const float in[2], const float out[2], float dt)
{
    const float vals[4] = { in[0], in[1], out[0], out[1] };
    bool changed = false;
    const int barW = getWidth() - juce::roundToInt (40.0f * uiScale);
    for (int k = 0; k < 4; ++k)
    {
        const float db = toDb (vals[k]);
        level[k] = db > level[k] ? db : juce::jmax (db, level[k] - 26.0f * dt, minDb);
        if (db >= hold[k]) { hold[k] = db; holdTimer[k] = 1.2f; }
        else if ((holdTimer[k] -= dt) <= 0.0f) hold[k] = juce::jmax (minDb, hold[k] - 30.0f * dt);

        const int p = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (level[k] - minDb) / -minDb) * (float) barW);
        const int hp = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (hold[k] - minDb) / -minDb) * (float) barW);
        if (p != shownPx[k] || hp != shownHold[k]) { shownPx[k] = p; shownHold[k] = hp; changed = true; }
    }
    if (changed) repaint();
}

void PeakMeters::paint (juce::Graphics& g)
{
    const float s = uiScale;
    auto r = getLocalBounds().toFloat();
    drawLcdWindow (g, r.reduced (2.0f * s), s);
    r = r.reduced (8.0f * s, 6.0f * s);
    auto labels = r.removeFromLeft (30.0f * s);
    const float barH = (r.getHeight() - 8.0f * s) / 4.0f;
    const int bw = juce::roundToInt (r.getWidth());
    const int bh = juce::roundToInt (barH - 2.0f * s);
    const float phys = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! litStrip.isValid() || std::abs (phys - stripsPhys) > 0.01f
        || litStrip.getWidth() != juce::roundToInt ((float) bw * phys))
        renderStrips (bw, bh, phys);

    g.setFont (Fonts::label (10.5f * s));
    g.setColour (colours::textDim);
    g.drawText ("IN", labels.withHeight (barH * 2.0f), juce::Justification::centredLeft);
    g.drawText ("OUT", labels.withTrimmedTop (barH * 2.0f + 8.0f * s), juce::Justification::centredLeft);

    for (int k = 0; k < 4; ++k)
    {
        const float y = r.getY() + (float) k * barH + (k >= 2 ? 8.0f * s : 0.0f);
        auto bar = juce::Rectangle<float> (r.getX(), y, (float) bw, (float) bh);
        g.drawImage (unlitStrip, bar);
        const int litPx = shownPx[k] < 0 ? 0 : shownPx[k];
        const float frac = (float) litPx / (float) juce::jmax (1, bw);
        if (frac > 0.0f)
        {
            const int srcW = juce::roundToInt (frac * (float) litStrip.getWidth());
            g.drawImage (litStrip, (int) bar.getX(), (int) bar.getY(), litPx, bh, 0, 0, juce::jmax (1, srcW), litStrip.getHeight());
        }
        if (shownHold[k] > 1)
        {
            g.setColour (juce::Colours::white);
            g.fillRect (bar.getX() + (float) shownHold[k] - 2.0f * s, bar.getY(), 2.0f * s, (float) bh);
        }
    }
}

//==============================================================================
void StatusLcd::setLines (const juce::String& a, const juce::String& b)
{
    if (a != line1 || b != line2)
    {
        line1 = a; line2 = b;
        repaint();
    }
}

void StatusLcd::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f * uiScale);
    drawLcdWindow (g, r, uiScale);
    r = r.reduced (8.0f * uiScale, 4.0f * uiScale);
    g.setFont (Fonts::lcd (12.5f * uiScale));
    g.setColour (colours::accent);
    g.drawText (line1, r.removeFromTop (r.getHeight() * 0.5f), juce::Justification::centredLeft);
    g.setColour (colours::accentHot.withAlpha (0.8f));
    g.drawText (line2, r, juce::Justification::centredLeft);
}
} // namespace xclip
