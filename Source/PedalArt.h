// The drawings behind the pedals and effects. Each one is made from the settings of its own block, so turning a knob or flipping a
// switch redraws it: more repeats on ECHO are more rings, a deeper VIBE opens its orbits, GRIT on LIFT roughens the stripes.
#pragma once

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <cmath>
#include <vector>

#include "KaholDSP.h"

namespace pedalart
{
constexpr float tau = juce::MathConstants<float>::twoPi;
constexpr float size = 320.0f, mid = 160.0f;   // the drawings live in a 320 x 320 square with the big knob at its centre

struct Art { float stroke = 0.0f; juce::Path path; };        // stroke 0: a filled shape
struct Settings { std::array<float, 4> k {}; std::array<bool, 3> s {}; };   // knobs and switches in the order the card shows them

inline bool operator== (const Settings& a, const Settings& b) { return a.k == b.k && a.s == b.s; }

// Turns per second of the moving drawings, slowed down where the real rate would flicker.
inline float rate (float v) { return juce::jmin (1.6f, 0.1f * std::pow (80.0f, v)); }

//==============================================================================
template <typename Fn>
void line (juce::Path& p, int n, bool closed, Fn&& at)
{
    for (int i = 0; i < n; ++i)
    {
        const juce::Point<float> q = at (i);
        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
    }
    if (closed) p.closeSubPath();
}

template <typename Fn>
void loop (juce::Path& p, int n, float x, float y, Fn&& radius)
{
    line (p, n, true, [&] (int i) { const float a = (float) i / (float) n * tau, r = radius (a, i); return juce::Point<float> (x + r * std::cos (a), y + r * std::sin (a)); });
}

template <typename Fn>
void across (juce::Path& p, float step, Fn&& y)
{
    line (p, (int) std::floor (size / step) + 1, false, [&] (int i) { const float x = (float) i * step; return juce::Point<float> (x, y (x)); });
}

inline void ring (juce::Path& p, float x, float y, float r) { p.addEllipse (x - r, y - r, 2.0f * r, 2.0f * r); }
inline void bar (juce::Path& p, float x, float w, float y0, float y1) { p.addRectangle (x - w * 0.5f, y0, w, y1 - y0); }

//==============================================================================
inline Art lift (const Settings& v, float)
{
    Art a; const float level = v.k[0]; const bool grit = v.s[0];
    const float rise = 6.0f + level * 190.0f, tight = mid / std::hypot (mid, rise);
    a.stroke = (grit ? 0.7f : 1.0f) * 38.0f * tight * (0.18f + level * 0.4f);
    for (int i = 0; i < 17; ++i)
        across (a.path, grit ? 8.0f : 160.0f, [&] (float x)
        {
            const float rough = grit ? (((int) (x / 8.0f)) % 2 != 0 ? 7.0f : -7.0f) : 0.0f;
            return (float) i * 38.0f - 130.0f + rise * std::abs (x - mid) / mid + rough;
        });
    return a;
}

inline Art octa (const Settings& v, float)
{
    Art a; a.stroke = 1.5f + v.k[2] * 5.0f;
    for (int i = 0; i < 7; ++i)
        loop (a.path, 16, mid, mid, [&] (float, int j) { return (54.0f + (float) i * (7.0f + v.k[0] * 30.0f)) * (j % 2 != 0 ? 1.0f + v.k[1] * 0.35f : 0.96f); });
    return a;
}

inline Art cry (const Settings& v, float turn)
{
    Art a;
    const float at = (v.s[0] ? 0.5f + 0.5f * std::sin (turn * tau) : v.k[0]) * 4.4f - 3.77f, tight = 2.2f - v.k[1] * 1.7f;
    for (int i = 0; i < 40; ++i)
    {
        const float b = (float) i / 40.0f * tau, d = std::atan2 (std::sin (b - at), std::cos (b - at)), w = 0.012f + 0.058f * std::exp (-(d * d) / (tight * tight));
        a.path.addTriangle (mid, mid, mid + 330.0f * std::cos (b - w), mid + 330.0f * std::sin (b - w), mid + 330.0f * std::cos (b + w), mid + 330.0f * std::sin (b + w));
    }
    return a;
}

// A furry ball: FUZZ grows the hair, BIAS below the middle tears gaps in it, above the middle combs it to one side.
// GERMANIUM hair is soft and uneven, SILICON hair straight and sharp.
inline Art fuzz (const Settings& v, float)
{
    Art a; const bool silicon = v.s[0]; const int n = silicon ? 120 : 84;
    const float starve = juce::jmax (0.0f, 1.0f - 2.0f * v.k[1]), lean = juce::jmax (0.0f, 2.0f * v.k[1] - 1.0f) * 0.5f;
    const float inner = 46.0f + v.k[2] * 34.0f, length = 10.0f + v.k[0] * 105.0f, w = silicon ? 0.014f : 0.027f;
    for (int i = 0; i < n; ++i)
    {
        const float b = (float) i / (float) n * tau, wild = 0.5f + 0.5f * std::sin ((float) i * 2.4f + 1.7f * std::sin ((float) i * 0.7f));
        if (std::sin (b * 5.0f + 0.6f) < starve * 2.0f - 1.0f) continue;
        const float r = inner + length * (silicon ? 0.75f + 0.25f * (float) (i % 2) : 0.45f + 0.55f * wild), bend = lean + (silicon ? 0.0f : 0.22f * (wild - 0.5f));
        auto at = [&] (float angle, float q) { return juce::Point<float> (mid + q * std::cos (angle), mid + q * std::sin (angle)); };
        const auto tip = at (b + bend, r);
        a.path.startNewSubPath (at (b - w, inner));
        a.path.quadraticTo (at (b - w * 0.5f, (inner + r) * 0.5f), tip);
        a.path.quadraticTo (at (b + w * 0.5f, (inner + r) * 0.5f), at (b + w, inner));
        a.path.closeSubPath();
    }
    return a;
}

inline Art sweep (const Settings& v, float)
{
    Art a; a.stroke = 5.0f - v.k[2] * 2.5f;   // the leaner the voice, the thinner the line
    const bool down = v.s[0], fast = v.s[1], hi = v.s[2];
    const float gap = 8.0f + v.k[0] * 42.0f, w = fast ? 22.0f : 38.0f, h = 20.0f + v.k[1] * 150.0f;
    for (int i = 0; i < 8; ++i)
    {
        const float c = (hi ? 170.0f : 90.0f) + (float) i * gap;
        across (a.path, 4.0f, [&] (float x)
        {
            const float u = (x - c) / w, y = 225.0f - h * std::exp (-(u * u)) + 0.12f * juce::jmax (0.0f, x - c);
            return down ? 330.0f - y : y;
        });
    }
    return a;
}

inline Art amber (const Settings& v, float)
{
    Art a; const int n = juce::roundToInt (8.0f + v.k[1] * 28.0f); const float g = v.k[0] * v.k[0] * 0.42f;
    for (int i = 0; i < 4; ++i)
        loop (a.path, n * 6, mid, mid, [&] (float b, int)
        {
            const float saw = std::fmod (b / tau * (float) n, 1.0f);
            return (46.0f + (float) i * (10.0f + v.k[2] * 34.0f)) * (1.0f + g * (1.0f - 2.0f * std::abs (saw * 2.0f - 1.0f)));
        });
    return a;
}

inline Art duo (const Settings& v, float)
{
    Art a; const float e = 2.0f + v.k[0] * v.k[0] * v.k[0] * 9.0f, r = 46.0f + v.k[2] * 48.0f, low = (0.5f - v.k[1]) * 130.0f;
    auto blob = [&] (float x, float y, float q)
    {
        loop (a.path, 72, x, y, [&] (float b, int) { return q / std::pow (std::pow (std::abs (std::cos (b)), e) + std::pow (std::abs (std::sin (b)), e), 1.0f / e); });
    };
    if (v.s[0])
    {
        a.stroke = 7.0f;
        for (float q : { 1.0f, 0.78f, 0.56f, 0.34f }) { blob (138.0f, mid, r * q); blob (238.0f, mid + low, r * q); }
    }
    else { blob (138.0f, mid, r); blob (238.0f, mid + low, r); }
    return a;
}

inline Art phase (const Settings& v, float turn)
{
    Art a; const float regen = v.k[2]; a.stroke = 3.0f + regen * 4.0f;
    for (int i = 0; i < 15; ++i)
        across (a.path, 5.0f, [&] (float x)
        {
            const float u = x / 27.0f + (float) i * 1.25f + turn * tau;
            return (float) i * 24.0f - 8.0f + (2.0f + v.k[1] * 34.0f) * (std::sin (u) + regen * 0.55f * std::sin (2.0f * u));
        });
    return a;
}

inline Art vibe (const Settings& v, float turn)
{
    Art a; const bool vibrato = v.s[0]; const int n = vibrato ? 3 : 6; a.stroke = vibrato ? 7.0f : 4.0f;
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i * tau * 0.5f / (float) n + turn * tau * 0.5f, b = 12.0f + v.k[1] * 100.0f, c = std::cos (t), z = std::sin (t);
        line (a.path, 56, true, [&] (int j) { const float u = (float) j / 56.0f * tau, x = 150.0f * std::cos (u), y = b * std::sin (u); return juce::Point<float> (mid + x * c - y * z, mid + x * z + y * c); });
    }
    return a;
}

inline Art slap (const Settings& v, float)
{
    Art a; a.stroke = 1.5f + v.k[2] * 15.0f;
    const int n = 1 + juce::roundToInt (v.k[1] * 9.0f);
    for (int i = 0; i < n; ++i) ring (a.path, mid + (float) (i + 1) * (10.0f + v.k[0] * 70.0f), mid, juce::jmax (8.0f, 60.0f - (float) i * 4.0f));
    ring (a.path, mid, mid, 60.0f);
    return a;
}

inline Art squeeze (const Settings& v, float)
{
    Art a; a.stroke = 2.0f + v.k[1] * 7.0f;
    for (int i = 0; i < 15; ++i)
    {
        const float o = (float) (i - 7) * 23.0f;
        across (a.path, 5.0f, [&] (float x) { const float u = (x - mid) / 88.0f; return mid + o * (1.0f - v.k[0] * 0.8f * std::exp (-(u * u))); });
    }
    return a;
}

inline Art sway (const Settings& v, float turn)
{
    Art a; const float depth = v.k[1];
    for (int i = 0; i < 20; ++i)
    {
        auto w = [&] (float f) { return 1.5f + 6.5f * (1.0f - depth + depth * (1.0f + std::cos ((float) i * 0.62f - turn * tau + f))); };
        const float x = (float) i * 17.0f;
        if (v.s[0]) { bar (a.path, x, w (0.0f), 0.0f, mid); bar (a.path, x, w (tau * 0.5f), mid, size); }
        else bar (a.path, x, w (0.0f), 0.0f, size);
    }
    return a;
}

inline Art chorus (const Settings& v, float turn)
{
    Art a; a.stroke = 4.0f; const int copies = juce::roundToInt (v.k[2] * 4.0f); const float d = 4.0f + v.k[1] * 38.0f;
    for (int i = 0; i < 4; ++i)
    {
        const float r = 56.0f + (float) i * 28.0f;
        if (! v.s[0]) ring (a.path, mid, mid, r);
        for (int j = 0; j < juce::jmax (copies, v.s[0] ? 1 : 0); ++j) { const float b = turn * tau + (float) j * tau / (float) juce::jmax (1, copies); ring (a.path, mid + d * std::cos (b), mid + d * std::sin (b), r); }
    }
    return a;
}

inline Art spring (const Settings& v, float)
{
    Art a; const float turns = 5.0f + v.k[2] * 14.0f, height = 22.0f + v.k[0] * 125.0f; a.stroke = 5.5f - v.k[2] * 3.0f + v.k[1] * 5.0f;
    line (a.path, 420, false, [&] (int i)
    {
        const float u = (float) i / 419.0f, t = u * turns * tau, fade = std::exp (-u * (1.0f - v.k[3]) * 5.0f);
        return juce::Point<float> (70.0f + u * 270.0f + (270.0f / turns) * 0.8f * std::cos (t), mid + height * fade * std::sin (t));
    });
    return a;
}

inline Art echo (const Settings& v, float turn)
{
    Art a; a.stroke = (2.0f + v.k[3] * 16.0f) * (v.s[0] ? 0.55f : 1.0f);
    const float gap = 9.0f + v.k[0] * 42.0f, half = 0.35f + v.k[2] * 1.05f, whole = std::floor (turn);
    const int n = 1 + juce::roundToInt (v.k[1] * 11.0f);
    for (int i = 0; i < n; ++i)
    {
        const float r = 56.0f + ((float) i + turn - whole) * gap;
        auto wave = [&] (float m, float q) { line (a.path, 25, false, [&] (int j) { const float b = m + ((float) j / 12.0f - 1.0f) * half; return juce::Point<float> (mid + q * std::cos (b), mid + q * std::sin (b)); }); };
        auto arc = [&] (float m) { wave (m, r); if (v.s[0]) { wave (m, r - gap * 0.31f); wave (m, r - gap * 0.64f); } };
        const bool right = (i + (int) whole) % 2 != 0;
        if (! v.s[1] || right) arc (0.0f);
        if (! v.s[1] || ! right) arc (tau * 0.5f);
    }
    return a;
}

// Swells that rise and thin out, with sparks above them. k[3] is the character: bowed waves, light arcs, slow deep hills.
inline Art shimmer (const Settings& v, float turn)
{
    Art a; const int voice = kahol::bloomOf (v.k[3]); a.stroke = voice == kahol::BloomDark ? 5.0f : voice == kahol::BloomStrings ? 3.2f : 2.4f;
    const int n = 4 + juce::roundToInt (v.k[0] * 6.0f);
    const float waves = voice == kahol::BloomStrings ? 2.5f : voice == kahol::BloomAiry ? 1.5f : 0.75f, tall = 10.0f + v.k[1] * 26.0f;
    for (int i = 0; i < n; ++i)
    {
        const float up = std::fmod ((float) i / (float) n + turn * 0.12f, 1.0f), y = 300.0f - up * 215.0f, half = 175.0f * (1.0f - 0.55f * up);
        const float h = tall * (1.0f - 0.5f * up) * std::sin (up * tau * 0.5f);
        line (a.path, 61, false, [&] (int j) { const float u = (float) j / 30.0f - 1.0f; return juce::Point<float> (mid + u * half, y - h * std::cos (u * waves * tau * 0.5f + (float) i * 0.9f) * (1.0f - u * u)); });
    }
    const int sparks = voice == kahol::BloomAiry ? 16 : voice == kahol::BloomStrings ? 7 : 0;
    for (int i = 0; i < sparks; ++i)
    {
        const float x = 100.0f + (float) ((i * 67) % 210), y = 245.0f - std::fmod ((float) (i * 41) + turn * 60.0f, 190.0f);
        const float q = (3.0f + v.k[2] * 11.0f) * (0.6f + 0.4f * std::sin ((float) i * 2.0f + turn * 5.0f));
        a.path.startNewSubPath (x - q, y); a.path.lineTo (x + q, y);
        a.path.startNewSubPath (x, y - q); a.path.lineTo (x, y + q);
    }
    return a;
}

inline Art room (const Settings& v)
{
    Art a; a.stroke = 3.5f; const bool hall = v.s[0];
    const int n = 2 + juce::roundToInt (v.k[0] * 7.0f);
    const float deep = 22.0f + (1.0f - v.k[1]) * 52.0f;
    for (int i = 0; i < n; ++i)
    {
        const float r = deep * std::pow (170.0f / deep, (float) i / (float) (n - 1));
        if (! hall) { a.path.addRectangle (mid - r * 1.25f, mid - r, 2.5f * r, 2.0f * r); continue; }
        a.path.startNewSubPath (mid - r * 1.25f, mid + r);
        a.path.lineTo (mid - r * 1.25f, mid - r * 0.45f);
        for (int j = 0; j < 13; ++j) { const float b = tau * 0.5f * (1.0f + (float) j / 12.0f); a.path.lineTo (mid + r * 1.25f * std::cos (b), mid - r * 0.45f + r * 0.75f * std::sin (b)); }
        a.path.lineTo (mid + r * 1.25f, mid + r);
        a.path.closeSubPath();
    }
    for (float x : { -1.0f, 1.0f })
        for (float y : { -1.0f, 1.0f })
        {
            const float f = hall && y < 0.0f ? 0.45f : 1.0f;
            a.path.startNewSubPath (mid + x * deep * 1.25f, mid + y * deep * f);
            a.path.lineTo (mid + x * 212.0f, mid + y * 170.0f * f);
        }
    return a;
}

//==============================================================================
inline Art pedal (int id, const Settings& v, float turn)
{
    using namespace kahol;
    switch (id)
    {
        case PedalOcta:  return octa (v, turn);
        case PedalCry:   return cry (v, turn);
        case PedalFuzz:  return fuzz (v, turn);
        case PedalLift:  return lift (v, turn);
        case PedalSweep: return sweep (v, turn);
        case PedalAmber: return amber (v, turn);
        case PedalDuo:   return duo (v, turn);
        case PedalPhase: return phase (v, turn);
        case PedalVibe:  return vibe (v, turn);
        case PedalSlap:  return slap (v, turn);
        default:         return {};
    }
}

inline Art effect (int id, const Settings& v, float turn)
{
    using namespace kahol;
    switch (id)
    {
        case FxSqueeze: return squeeze (v, turn);
        case FxSway:    return sway (v, turn);
        case FxSpring:  return spring (v, turn);
        case FxChorus:  return chorus (v, turn);
        case FxEcho:    return echo (v, turn);
        case FxShimmer: return shimmer (v, turn);
        case FxRoom:    return room (v);
        default:        return {};
    }
}

inline float pedalTurns (int id, const Settings& v)
{
    using namespace kahol;
    return id == PedalCry ? (v.s[0] ? rate (v.k[2]) : 0.0f) : id == PedalPhase ? rate (v.k[0]) : id == PedalVibe ? rate (v.k[0]) * 0.5f : 0.0f;
}

inline float effectTurns (int id, const Settings& v)
{
    using namespace kahol;
    return id == FxSway || id == FxChorus ? rate (v.k[0]) : id == FxEcho ? 0.35f / (0.4f + v.k[0]) : id == FxShimmer ? 0.3f : 0.0f;
}
} // namespace pedalart
