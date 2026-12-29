// Keeps a component that stands still as a picture, so that drawing it again along with something that moves costs next to nothing.
// It does what setBufferedToImage does, but lays the picture exactly on the pixels of the screen. The window is rarely at a round scale, and
// off the pixels every copy has to be interpolated, which is slow and a little soft.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace kahol_ui
{
// How far the top left corner of c lies past a whole pixel of the screen. scale: physical pixels for one unit of c.
inline juce::Point<float> pastPixel (const juce::Component& c, float scale)
{
    const auto* top = c.getTopLevelComponent();
    const auto origin = top->getLocalPoint (&c, juce::Point<float>());
    const float within = (top->getLocalPoint (&c, juce::Point<float> (1000.0f, 0.0f)).x - origin.x) / 1000.0f;
    const auto pixel = origin * (scale / juce::jmax (0.001f, within));
    auto past = [] (float v) { const float f = v - std::floor (v); return f > 0.998f || f < 0.002f ? 0.0f : f; };
    return { past (pixel.x), past (pixel.y) };
}

// From the pixels of a picture drawn with that offset back to the units of its component.
inline juce::AffineTransform fromPixels (juce::Point<float> past, float scale)
{
    float inverse = 1.0f / scale;
    for (float f : { inverse, std::nextafter (inverse, 0.0f), std::nextafter (inverse, 2.0f * inverse) })
        if (juce::exactlyEqual (f * scale, 1.0f)) { inverse = f; break; }   // exactly one pixel for one pixel, or the copy is interpolated after all
    return juce::AffineTransform::translation (-past.x, -past.y).scaled (inverse);
}

class StillPicture final : public juce::CachedComponentImage
{
public:
    explicit StillPicture (juce::Component& c) : owner (c) {}

    static void set (juce::Component& c, bool still)
    {
        if (still != (c.getCachedComponentImage() != nullptr)) c.setCachedComponentImage (still ? new StillPicture (c) : nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = owner.getLocalBounds();
        if (bounds.isEmpty()) return;
        const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto offset = pastPixel (owner, s);
        const int w = (int) std::ceil ((float) bounds.getWidth() * s + offset.x), h = (int) std::ceil ((float) bounds.getHeight() * s + offset.y);
        if (image.isNull() || image.getWidth() != w || image.getHeight() != h || ! juce::exactlyEqual (s, scale) || offset != past)
        {
            image = juce::Image (juce::Image::ARGB, w, h, true, *g.getInternalContext().getPreferredImageTypeForTemporaryImages());
            scale = s; past = offset;
            valid = false;
        }
        if (! valid)   // always the whole picture: between the pixels, the edge of a part would show
        {
            image.clear (image.getBounds());
            juce::Graphics into (image);
            into.addTransform (juce::AffineTransform::scale (scale).translated (past));
            owner.paintEntireComponent (into, true);
            valid = true;
        }
        g.setColour (juce::Colours::black.withAlpha (owner.getAlpha()));
        g.drawImageTransformed (image, fromPixels (past, scale), false);
    }

    bool invalidateAll() override                          { valid = false; return true; }
    bool invalidate (const juce::Rectangle<int>&) override { valid = false; return true; }
    void releaseResources() override                       { image = {}; }

private:
    juce::Component& owner;
    juce::Image image;
    juce::Point<float> past;
    float scale = 0.0f;
    bool valid = false;
};
} // namespace kahol_ui
