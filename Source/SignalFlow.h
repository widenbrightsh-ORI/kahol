// The way of the sound across the window, drawn as a cable: the guitar comes in at the left, runs through the pedals, down into the amp,
// across to the cabinet, down through the effects and out at the right. Arrows show the direction, and while sound runs through the rig
// or a card is being dragged, light travels along it. At rest it is a still drawing and costs nothing.
#pragma once

#include "EditorStyle.h"

namespace kahol_ui
{
class SignalFlow final : public juce::Component
{
public:
    explicit SignalFlow (const Palette& p) : pal (p) { setInterceptsMouseClicks (false, false); }

    struct Row { juce::Array<juce::Rectangle<int>> cards; juce::Rectangle<int> view, held; };   // the cards from first to last; held: the one in the hand, if any

    // Works the route out again and draws only the pieces that changed.
    void setRoute (const Row& pedals, const Row& effects, juce::Rectangle<int> amp, juce::Rectangle<int> cab, juce::Colour newColour)
    {
        std::vector<Piece> next;
        const float left = 12.0f, w = (float) getWidth();
        const float pedalY = (float) pedals.view.getCentreY(), ampY = (float) amp.getCentreY(), effectY = (float) effects.view.getCentreY();
        const float above = ((float) pedals.view.getBottom() + (float) cab.getY()) * 0.5f, below = ((float) cab.getBottom() + (float) effects.view.getY()) * 0.5f;
        const float ampX = (float) amp.getX();

        if (pedals.cards.isEmpty())
            next.push_back ({ { { 6.0f, pedalY }, { left, pedalY }, { left, ampY }, { ampX, ampY } }, true, false });
        else
        {
            const float end = (float) juce::jmin (pedals.view.getRight(), pedals.cards.getLast().getRight()), turn = end + 6.0f;
            next.push_back ({ { { 6.0f, pedalY }, { (float) pedals.view.getX(), pedalY } }, true, false });
            addLinks (next, pedals, pedalY);
            next.push_back ({ { { end, pedalY }, { turn, pedalY }, { turn, above }, { left, above }, { left, ampY }, { ampX, ampY } }, false, false });
        }
        next.push_back ({ { { (float) amp.getRight(), ampY }, { (float) cab.getX(), ampY } }, false, false });
        const float down = (float) cab.getCentreX();
        next.push_back ({ { { down, (float) cab.getBottom() }, { down, below }, { left, below }, { left, effectY }, { (float) effects.view.getX(), effectY } }, false, false });
        addLinks (next, effects, effectY);
        next.push_back ({ { { (float) effects.view.getRight(), effectY }, { w - 6.0f, effectY } }, false, true });

        // where each piece starts along the whole way, the stretch behind the cards included
        float at = 0.0f;
        for (size_t i = 0; i < next.size(); ++i)
        {
            if (i > 0) at += next[i - 1].points.back().getDistanceFrom (next[i].points.front());
            next[i].start = at;
            at += next[i].length();
        }
        total = at;

        const bool all = newColour != colour;
        colour = newColour;
        for (const auto& p : pieces) if (all || std::find (next.begin(), next.end(), p) == next.end()) repaint (p.area());
        for (const auto& p : next) if (all || std::find (pieces.begin(), pieces.end(), p) == pieces.end()) repaint (p.area());
        pieces = std::move (next);
    }

    // running: sound goes through the rig, or a card is being dragged. dt in seconds.
    void follow (bool running, float dt)
    {
        const float target = running ? 1.0f : 0.0f;
        if (light <= 0.0f && ! running) return;
        repaintLights();
        light = running ? juce::jmin (target, light + 4.0f * dt) : juce::jmax (target, light - 1.2f * dt);
        travelled = std::fmod (travelled + speed * dt, juce::jmax (1.0f, total));
        repaintLights();
    }

    void paint (juce::Graphics& g) override
    {
        const auto clip = g.getClipBounds();
        for (const auto& p : pieces)
        {
            if (! clip.intersects (p.area())) continue;
            juce::Path line;
            line.startNewSubPath (p.points.front());
            for (size_t i = 1; i < p.points.size(); ++i) line.lineTo (p.points[i]);
            g.setColour (colour.withAlpha (pal.side ? 0.45f : 0.4f));
            g.strokePath (pal.side ? line : line.createPathWithRoundedCorners (6.0f), juce::PathStrokeType (2.0f));
            g.setColour (colour);
            if (p.first) g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (p.points.front()));
            if (p.last)  g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (p.points.back()));
            for (size_t i = 1; i < p.points.size(); ++i)
            {
                const auto a = p.points[i - 1], b = p.points[i];
                const float len = a.getDistanceFrom (b);
                if (len > 300.0f) for (int k = 1; k <= 5; ++k) arrow (g, a + (b - a) * ((float) k / 6.0f), b - a);
                else if (i + 1 == p.points.size()) arrow (g, p.points.size() == 2 ? (a + b) * 0.5f + (p.first ? juce::Point<float> (3.0f, 0.0f) : p.last ? juce::Point<float> (-3.0f, 0.0f) : juce::Point<float>()) : b.translated (-6.0f, 0.0f), b - a);
            }
        }
        if (light <= 0.0f) return;
        for (int i = 0; i < numLights; ++i)
            streaks (position (i), [&] (juce::Point<float> a, juce::Point<float> b)
            {
                g.setColour (glowColour().withAlpha (0.35f * light));
                g.drawLine ({ a, b }, 6.0f);
                g.setColour (glowColour().withAlpha (light));
                g.drawLine ({ a, b }, 3.0f);
            });
    }

private:
    struct Piece
    {
        std::vector<juce::Point<float>> points;
        bool first, last;
        float start = 0.0f;
        bool operator== (const Piece& o) const { return points == o.points && first == o.first && last == o.last; }
        float length() const { float l = 0.0f; for (size_t i = 1; i < points.size(); ++i) l += points[i - 1].getDistanceFrom (points[i]); return l; }
        juce::Rectangle<int> area() const { return juce::Rectangle<float>::findAreaContainingPoints (points.data(), (int) points.size()).expanded (8.0f).getSmallestIntegerContainer(); }
    };

    static constexpr int numLights = 4;
    static constexpr float speed = 540.0f, tail = 60.0f;

    static void addLinks (std::vector<Piece>& pieces, const Row& row, float y)
    {
        for (int i = 1; i < row.cards.size(); ++i)
        {
            const auto a = row.cards[i - 1], b = row.cards[i];
            const juce::Rectangle<int> between = juce::Rectangle<int>::leftTopRightBottom (a.getRight(), (int) y - 4, b.getX(), (int) y + 4);
            // only where the two really stand next to each other: not under the card in the hand, and not past the end of the row
            if (b.getX() - a.getRight() < 6 || b.getX() - a.getRight() > 40 || between.getX() < row.view.getX() || between.getRight() > row.view.getRight() - 24) continue;
            if (! row.held.isEmpty() && row.held.intersects (between)) continue;
            pieces.push_back ({ { { (float) a.getRight(), y }, { (float) b.getX(), y } }, false, false });
        }
    }

    juce::Colour glowColour() const { return pal.side ? colour.brighter (0.5f) : colour; }
    float position (int i) const { return std::fmod (travelled + total * (float) i / (float) numLights, juce::jmax (1.0f, total)); }

    static void arrow (juce::Graphics& g, juce::Point<float> tip, juce::Point<float> direction)
    {
        juce::Path p;
        p.startNewSubPath (-2.5f, -5.0f); p.lineTo (2.5f, 0.0f); p.lineTo (-2.5f, 5.0f);
        g.strokePath (p, juce::PathStrokeType (2.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded),
                      juce::AffineTransform::rotation (std::atan2 (direction.y, direction.x)).translated (tip));
    }

    // The straight stretches that a light with its tail covers right now.
    template <typename Draw> void streaks (float head, Draw&& draw) const
    {
        for (const auto& p : pieces)
        {
            float at = p.start;
            for (size_t i = 1; i < p.points.size(); ++i)
            {
                const auto a = p.points[i - 1], b = p.points[i];
                const float len = a.getDistanceFrom (b), from = juce::jmax (0.0f, head - tail - at), to = juce::jmin (len, head - at);
                if (to > from && len > 0.0f) draw (a + (b - a) * (from / len), a + (b - a) * (to / len));
                at += len;
            }
        }
    }

    // Only sideways from the cable: a pixel more along it would touch the cards at its ends and make them draw themselves again.
    void repaintLights()
    {
        for (int i = 0; i < numLights; ++i)
            streaks (position (i), [this] (juce::Point<float> a, juce::Point<float> b)
            {
                const bool flat = juce::approximatelyEqual (a.y, b.y);
                repaint (juce::Rectangle<float> (a, b).expanded (flat ? 0.0f : 3.0f, flat ? 3.0f : 0.0f).getSmallestIntegerContainer());
            });
    }

    const Palette& pal;
    juce::Colour colour;
    std::vector<Piece> pieces;
    float total = 1.0f, travelled = 0.0f, light = 0.0f;
};
} // namespace kahol_ui
