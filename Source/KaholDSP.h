// KAHOL signal engine. Portable C++17, no framework dependencies.
// The maths mirrors the browser version one to one, so both sound the same.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

#include "OpenDrive.h"

namespace kahol
{
static constexpr double kPi = 3.14159265358979323846;

inline float lerp (float a, float b, float t) noexcept   { return a + (b - a) * t; }
inline float expo (float a, float b, float t) noexcept   { return a * std::pow (b / a, t); }
inline float fromDb (float d) noexcept                   { return std::pow (10.0f, d / 20.0f); }
inline float clampf (float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }
inline float qdb (float q) noexcept                      { return 20.0f * std::log10 (q); }
inline float rect (float x) noexcept                     { return std::min (std::fabs (x), 1.0f); }   // rectifier for the envelope followers

//==============================================================================
// Parameters. One list drives the engine, the plugin parameters and the editor.
enum Fmt { Fmt10, FmtInDb, FmtOutDb, FmtLevelDb, FmtCompDb, FmtLiftDb, FmtSlapMs, FmtEchoMs, FmtHz, FmtRoomS, FmtGate, FmtChorusHz, FmtSemi, FmtSlowHz };

#define KAHOL_FLOATS(X) \
    X (inGain,      "in.gain",       "INPUT",    0.3333333f, FmtInDb)    \
    X (inGate,      "in.gate",       "GATE",     0.0f,       FmtGate)    \
    X (outMaster,   "out.master",    "OUTPUT",   0.75f,      FmtOutDb)   \
    X (liftLevel,   "lift.level",    "LEVEL",    0.35f,      FmtLiftDb)  \
    X (sweepSens,   "sweep.sens",    "SENS",     0.55f,      Fmt10)      \
    X (sweepPeak,   "sweep.peak",    "PEAK",     0.5f,       Fmt10)      \
    X (amberGain,   "amber.gain",    "GAIN",     0.35f,      Fmt10)      \
    X (amberTreble, "amber.treble",  "TREBLE",   0.5f,       Fmt10)      \
    X (amberLevel,  "amber.level",   "LEVEL",    0.55f,      Fmt10)      \
    X (duoGain,     "duo.gain",      "GAIN",     0.3f,       Fmt10)      \
    X (duoTone,     "duo.tone",      "TONE",     0.5f,       Fmt10)      \
    X (duoLevel,    "duo.level",     "LEVEL",    0.55f,      Fmt10)      \
    X (slapTime,    "slap.time",     "TIME",     0.25f,      FmtSlapMs)  \
    X (slapFb,      "slap.fb",       "REPEATS",  0.2f,       Fmt10)      \
    X (slapBlend,   "slap.blend",    "BLEND",    0.3f,       Fmt10)      \
    X (glassVol,    "glass.vol",     "VOLUME",   0.45f,      Fmt10)      \
    X (glassBass,   "glass.bass",    "BASS",     0.45f,      Fmt10)      \
    X (glassTreble, "glass.treble",  "TREBLE",   0.55f,      Fmt10)      \
    X (headGain,    "head.gain",     "GAIN",     0.45f,      Fmt10)      \
    X (headBass,    "head.bass",     "BASS",     0.5f,       Fmt10)      \
    X (headMid,     "head.mid",      "MIDDLE",   0.5f,       Fmt10)      \
    X (headTreble,  "head.treble",   "TREBLE",   0.55f,      Fmt10)      \
    X (headMaster,  "head.master",   "MASTER",   0.5f,       Fmt10)      \
    X (edgeGain,    "edge.gain",     "GAIN",     0.5f,       Fmt10)      \
    X (edgeBass,    "edge.bass",     "BASS",     0.45f,      Fmt10)      \
    X (edgeMid,     "edge.mid",      "MIDDLE",   0.55f,      Fmt10)      \
    X (edgeTreble,  "edge.treble",   "TREBLE",   0.55f,      Fmt10)      \
    X (edgePres,    "edge.pres",     "PRESENCE", 0.5f,       Fmt10)      \
    X (edgeMaster,  "edge.master",   "MASTER",   0.5f,       Fmt10)      \
    X (stackGain,   "stack.gain",    "GAIN",     0.5f,       Fmt10)      \
    X (stackBass,   "stack.bass",    "BASS",     0.5f,       Fmt10)      \
    X (stackMid,    "stack.mid",     "MIDDLE",   0.55f,      Fmt10)      \
    X (stackTreble, "stack.treble",  "TREBLE",   0.55f,      Fmt10)      \
    X (stackPres,   "stack.pres",    "PRESENCE", 0.5f,       Fmt10)      \
    X (stackMaster, "stack.master",  "MASTER",   0.5f,       Fmt10)      \
    X (trioGlass,   "trio.glass",    "GLASS",    0.7f,       Fmt10)      \
    X (trioHead,    "trio.head",     "HEADROOM", 0.7f,       Fmt10)      \
    X (trioEdge,    "trio.edge",     "EDGE",     0.5f,       Fmt10)      \
    X (ampLevel,    "amp.level",     "LEVEL",    0.6f,       FmtLevelDb) \
    X (cabPos,      "cab.pos",       "POSITION", 0.35f,      Fmt10)      \
    X (cabDist,     "cab.dist",      "DISTANCE", 0.2f,       Fmt10)      \
    X (compAmt,     "comp.amt",      "SQUEEZE",  0.35f,      Fmt10)      \
    X (compLevel,   "comp.level",    "LEVEL",    0.3333333f, FmtCompDb)  \
    X (tremSpeed,   "trem.speed",    "SPEED",    0.45f,      FmtHz)      \
    X (tremDepth,   "trem.depth",    "DEPTH",    0.6f,       Fmt10)      \
    X (springMix,   "spring.mix",    "MIX",      0.3f,       Fmt10)      \
    X (springTone,  "spring.tone",   "TONE",     0.55f,      Fmt10)      \
    X (springDecay, "spring.decay",  "DECAY",    0.5f,       Fmt10)      \
    X (echoTime,    "echo.time",     "TIME",     0.58f,      FmtEchoMs)  \
    X (echoFb,      "echo.fb",       "REPEATS",  0.3f,       Fmt10)      \
    X (echoTone,    "echo.tone",     "TONE",     0.6f,       Fmt10)      \
    X (echoMix,     "echo.mix",      "MIX",      0.25f,      Fmt10)      \
    X (roomMix,     "room.mix",      "MIX",      0.25f,      Fmt10)      \
    X (roomDecay,   "room.decay",    "DECAY",    0.4f,       FmtRoomS)   \
    X (razorGain,   "razor.gain",    "GAIN",     0.55f,      Fmt10)      \
    X (razorBass,   "razor.bass",    "BASS",     0.5f,       Fmt10)      \
    X (razorMid,    "razor.mid",     "MIDDLE",   0.5f,       Fmt10)      \
    X (razorTreble, "razor.treble",  "TREBLE",   0.55f,      Fmt10)      \
    X (razorPres,   "razor.pres",    "PRESENCE", 0.5f,       Fmt10)      \
    X (razorMaster, "razor.master",  "MASTER",   0.5f,       Fmt10)      \
    X (ironGain,    "iron.gain",     "GAIN",     0.6f,       Fmt10)      \
    X (ironBass,    "iron.bass",     "BASS",     0.55f,      Fmt10)      \
    X (ironMid,     "iron.mid",      "MIDDLE",   0.45f,      Fmt10)      \
    X (ironTreble,  "iron.treble",   "TREBLE",   0.55f,      Fmt10)      \
    X (ironPres,    "iron.pres",     "PRESENCE", 0.5f,       Fmt10)      \
    X (ironMaster,  "iron.master",   "MASTER",   0.5f,       Fmt10)      \
    X (velvetGain,  "velvet.gain",   "GAIN",     0.55f,      Fmt10)      \
    X (velvetBass,  "velvet.bass",   "BASS",     0.5f,       Fmt10)      \
    X (velvetMid,   "velvet.mid",    "MIDDLE",   0.6f,       Fmt10)      \
    X (velvetTreble,"velvet.treble", "TREBLE",   0.5f,       Fmt10)      \
    X (velvetPres,  "velvet.pres",   "PRESENCE", 0.45f,      Fmt10)      \
    X (velvetMaster,"velvet.master", "MASTER",   0.5f,       Fmt10)      \
    X (blendRazor,  "blend.razor",   "RAZOR",    0.7f,       Fmt10)      \
    X (blendIron,   "blend.iron",    "IRON",     0.6f,       Fmt10)      \
    X (blendVelvet, "blend.velvet",  "VELVET",   0.5f,       Fmt10)      \
    X (chorusRate,  "chorus.rate",   "RATE",     0.35f,      FmtChorusHz) \
    X (chorusDepth, "chorus.depth",  "DEPTH",    0.5f,       Fmt10)      \
    X (chorusMix,   "chorus.mix",    "MIX",      0.5f,       Fmt10)      \
    X (blendStack,  "blend.stack",   "D.STACK",    0.25f,       Fmt10)      \
    X (hstackGain,  "hstack.gain",   "GAIN",     0.6f,       Fmt10)      \
    X (hstackBass,  "hstack.bass",   "BASS",     0.5f,       Fmt10)      \
    X (hstackMid,   "hstack.mid",    "MID",      0.5f,       Fmt10)      \
    X (hstackTreble,"hstack.treble", "TREBLE",   0.5f,       Fmt10)      \
    X (hstackPres,  "hstack.pres",   "PRESENCE", 0.5f,       Fmt10)      \
    X (hstackMaster,"hstack.master", "MASTER",   0.5f,       Fmt10)      \
    X (roomShimTone,"room.shimtone", "S.TONE",   0.5f,       Fmt10)      \
    X (inTune,      "in.tune",       "TUNE",     0.5f,       FmtSemi)    \
    X (octaSub,     "octa.sub",      "SUB",      0.35f,      Fmt10)      \
    X (octaUp,      "octa.up",       "UP",       0.0f,       Fmt10)      \
    X (octaDry,     "octa.dry",      "DRY",      0.8f,       Fmt10)      \
    X (cryPos,      "cry.pos",       "POSITION", 0.5f,       Fmt10)      \
    X (cryPeak,     "cry.peak",      "PEAK",     0.5f,       Fmt10)      \
    X (crySpeed,    "cry.speed",     "SPEED",    0.3f,       FmtHz)      \
    X (phaseSpeed,  "phase.speed",   "SPEED",    0.3f,       FmtSlowHz)  \
    X (phaseDepth,  "phase.depth",   "DEPTH",    0.7f,       Fmt10)      \
    X (phaseRegen,  "phase.regen",   "REGEN",    0.35f,      Fmt10)      \
    X (vibeSpeed,   "vibe.speed",    "SPEED",    0.35f,      FmtHz)      \
    X (vibeInt,     "vibe.int",      "INTENSITY",0.6f,       Fmt10)

#define KAHOL_BOOLS(X) \
    X (liftOn,      "lift.on",      "LIFT",     false, "OFF",    "ON")       \
    X (liftGrit,    "lift.grit",    "GRIT",     false, "CLEAN",  "GRIT")     \
    X (sweepOn,     "sweep.on",     "SWEEP",    false, "OFF",    "ON")       \
    X (sweepDown,   "sweep.down",   "DIR",      false, "UP",     "DOWN")     \
    X (sweepFast,   "sweep.fast",   "SPEED",    true,  "SLOW",   "FAST")     \
    X (sweepHi,     "sweep.hi",     "RANGE",    false, "LO",     "HI")       \
    X (amberOn,     "amber.on",     "AMBER",    false, "OFF",    "ON")       \
    X (duoOn,       "duo.on",       "DUO",      false, "OFF",    "ON")       \
    X (duoOpen,     "duo.open",     "VOICE",    false, "MID",    "OPEN")     \
    X (slapOn,      "slap.on",      "SLAP",     false, "OFF",    "ON")       \
    X (glassBright, "glass.bright", "BRIGHT",   true,  "NORMAL", "BRIGHT")   \
    X (headBright,  "head.bright",  "BRIGHT",   false, "NORMAL", "BRIGHT")   \
    X (headDeep,    "head.deep",    "DEEP",     true,  "FLAT",   "DEEP")     \
    X (headBoost,   "head.boost",   "BOOST",    false, "NORMAL", "BOOST")    \
    X (edgeBright,  "edge.bright",  "BRIGHT",   false, "NORMAL", "BRIGHT")   \
    X (edgeThick,   "edge.thick",   "VOICE",    false, "OPEN",   "THICK")    \
    X (stackLead,   "stack.lead",   "GAIN MODE", false, "CRUNCH", "LEAD")    \
    X (stackTight,  "stack.tight",  "LOW END",  false, "OPEN",   "TIGHT")    \
    X (compOn,      "comp.on",      "SQUEEZE",  false, "OFF",    "ON")       \
    X (tremOn,      "trem.on",      "SWAY",     false, "OFF",    "ON")       \
    X (tremHarm,    "trem.harm",    "MODE",     true,  "AMP",    "HARMONIC") \
    X (springOn,    "spring.on",    "SPRING",   true,  "OFF",    "ON")       \
    X (echoOn,      "echo.on",      "ECHO",     false, "OFF",    "ON")       \
    X (echoPing,    "echo.ping",    "STEREO",   false, "MONO",   "PING")     \
    X (roomOn,      "room.on",      "ROOM",     false, "OFF",    "ON")       \
    X (roomHall,    "room.hall",    "TYPE",     false, "PLATE",  "HALL")     \
    X (roomShimmer, "room.shimmer", "SHIMMER",  false, "PURE",   "SHIM")     \
    X (razorTight,  "razor.tight",  "LOW END",  true,  "OPEN",   "TIGHT")    \
    X (razorBright, "razor.bright", "BRIGHT",   false, "NORMAL", "BRIGHT")   \
    X (ironScoop,   "iron.scoop",   "MIDS",     true,  "FLAT",   "SCOOP")    \
    X (ironDeep,    "iron.deep",    "DEEP",     true,  "FLAT",   "DEEP")     \
    X (velvetLong,  "velvet.long",  "SUSTAIN",  false, "NORMAL", "LONG")     \
    X (velvetWarm,  "velvet.warm",  "VOICE",    false, "OPEN",   "WARM")     \
    X (chorusOn,    "chorus.on",    "CHORUS",   false, "OFF",    "ON")       \
    X (hstackTight, "hstack.tight", "LOW END",  true,  "OPEN",   "TIGHT")    \
    X (hstackBright,"hstack.bright","BRIGHT",   false, "NORMAL", "BRIGHT")      \
    X (octaOn,      "octa.on",      "OCTA",     false, "OFF",    "ON")       \
    X (cryOn,       "cry.on",       "CRY",      false, "OFF",    "ON")       \
    X (cryAuto,     "cry.auto",     "MODE",     false, "MANUAL", "AUTO")     \
    X (phaseOn,     "phase.on",     "PHASE",    false, "OFF",    "ON")       \
    X (vibeOn,      "vibe.on",      "VIBE",     false, "OFF",    "ON")       \
    X (vibeVib,     "vibe.vib",     "MODE",     false, "CHORUS", "VIBRATO")

#define X(e, k, l, d, f) e,
enum F : int { KAHOL_FLOATS (X) NF };
#undef X
#define X(e, k, l, d, off, on) e,
enum B : int { KAHOL_BOOLS (X) NB };
#undef X

struct FloatDesc { const char* key; const char* label; float def; Fmt fmt; };
struct BoolDesc  { const char* key; const char* label; bool def; const char* off; const char* on; };

#define X(e, k, l, d, f) { k, l, d, f },
static const FloatDesc kFloats[NF] = { KAHOL_FLOATS (X) };
#undef X
#define X(e, k, l, d, off, on) { k, l, d, off, on },
static const BoolDesc kBools[NB] = { KAHOL_BOOLS (X) };
#undef X

// TRIO plays the first three amps together. Amps added later are appended, so the earlier numbers stay stable for saved sessions.
// RAZOR, IRON and VELVET are the Dark Side set: modern tight high gain, heavy high gain, and a singing lead amp.
// BLEND is the Dark Side's TRIO: STACK, RAZOR, IRON and VELVET side by side.
// HiStack is the Dark Side's STACK: the same amp with a hotter, always-on third stage, and its own settings.
enum Amp : int { Glass = 0, Head, Edge, Trio, Stack, Razor, Iron, Velvet, Blend, HiStack, NumAmps };
static const char* const kAmpKeys[NumAmps] = { "glass", "head", "edge", "trio", "stack", "razor", "iron", "velvet", "blend", "hstack" };
static constexpr int kNumVox = 8;                                   // amp circuits: glass, head, edge, stack, razor, iron, velvet, hi stack
// TRIO and BLEND have no circuit of their own
inline int voxOf (int amp) noexcept { return amp < Trio ? amp : (amp == HiStack ? 7 : (amp == Blend ? -1 : amp - 1)); }
inline bool isDarkSideAmp (int amp) noexcept { return amp >= Razor; }
inline bool isDarkSideOnly (int amp) noexcept { return amp >= Razor; }

//==============================================================================
// The order of the signal chain. The pedals run in one row before the amp and the effects in another after the microphone; the
// player can reorder each row, and the order belongs to the sound. These numbers are only names for the blocks. The arrays in
// Params hold the order, and their defaults are the order every sound had before it could be changed.
enum Pedal : int { PedalOcta = 0, PedalCry, PedalLift, PedalSweep, PedalAmber, PedalDuo, PedalPhase, PedalVibe, PedalSlap, NumPedals };
enum Effect : int { FxSqueeze = 0, FxSway, FxSpring, FxChorus, FxEcho, FxRoom, NumEffects };
static const char* const kPedalKeys[NumPedals] = { "octa", "cry", "lift", "sweep", "amber", "duo", "phase", "vibe", "slap" };
static const char* const kEffectKeys[NumEffects] = { "comp", "trem", "spring", "chorus", "echo", "room" };
static constexpr int kPedalOn[NumPedals] = { octaOn, cryOn, liftOn, sweepOn, amberOn, duoOn, phaseOn, vibeOn, slapOn };
static constexpr int kEffectOn[NumEffects] = { compOn, tremOn, springOn, chorusOn, echoOn, roomOn };
// The pedals a sound shows on its board when it does not say. A pedal that is switched on always shows.
static constexpr unsigned kDefaultBoard = 1u << PedalLift | 1u << PedalSweep | 1u << PedalAmber | 1u << PedalDuo | 1u << PedalSlap;

struct Params
{
    float f[NF];
    bool b[NB];
    int amp = Glass;
    bool cabBypass = false;   // true while an external cabinet IR replaces the built-in cabinet
    unsigned char pedals[NumPedals], effects[NumEffects];   // which block sits at each place of the row, first to last
    unsigned board = kDefaultBoard;                          // the pedals shown on the board, one bit each. Has no say in the sound.

    Params()
    {
        for (int i = 0; i < NumPedals; ++i) pedals[i] = (unsigned char) i;
        for (int i = 0; i < NumEffects; ++i) effects[i] = (unsigned char) i;
        for (int i = 0; i < NF; ++i) f[i] = kFloats[i].def;
        for (int i = 0; i < NB; ++i) b[i] = kBools[i].def;
    }
};

//==============================================================================
// Biquad using the Web Audio API coefficient conventions (Q in dB for low/high-pass).
struct Biquad
{
    enum Type { LP, HP, PK, LS, HS };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;

    void set (Type type, double sr, double f, double q, double gainDb = 0.0) noexcept
    {
        f = std::min (std::max (f, 5.0), sr * 0.495);
        const double w = 2.0 * kPi * f / sr, cs = std::cos (w), sn = std::sin (w);
        double B0, B1, B2, A0, A1, A2;

        if (type == LP || type == HP)
        {
            const double al = sn / (2.0 * std::pow (10.0, q / 20.0));
            if (type == LP) { B0 = (1 - cs) / 2; B1 = 1 - cs; B2 = B0; }
            else            { B0 = (1 + cs) / 2; B1 = -(1 + cs); B2 = B0; }
            A0 = 1 + al; A1 = -2 * cs; A2 = 1 - al;
        }
        else if (type == PK)
        {
            const double A = std::pow (10.0, gainDb / 40.0), al = sn / (2.0 * q);
            B0 = 1 + al * A; B1 = -2 * cs; B2 = 1 - al * A;
            A0 = 1 + al / A; A1 = -2 * cs; A2 = 1 - al / A;
        }
        else
        {
            const double A = std::pow (10.0, gainDb / 40.0), k = std::sqrt (2.0) * sn * std::sqrt (A);
            if (type == LS)
            {
                B0 = A * ((A + 1) - (A - 1) * cs + k); B1 = 2 * A * ((A - 1) - (A + 1) * cs); B2 = A * ((A + 1) - (A - 1) * cs - k);
                A0 = (A + 1) + (A - 1) * cs + k;       A1 = -2 * ((A - 1) + (A + 1) * cs);    A2 = (A + 1) + (A - 1) * cs - k;
            }
            else
            {
                B0 = A * ((A + 1) + (A - 1) * cs + k); B1 = -2 * A * ((A - 1) + (A + 1) * cs); B2 = A * ((A + 1) + (A - 1) * cs - k);
                A0 = (A + 1) - (A - 1) * cs + k;       A1 = 2 * ((A - 1) - (A + 1) * cs);      A2 = (A + 1) - (A - 1) * cs - k;
            }
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }

    inline double tick (double x) noexcept
    {
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = (std::fabs (y) < 1e-30 ? 0.0 : y);
        return y1;
    }

    void reset() noexcept { x1 = x2 = y1 = y2 = 0; }
};

// Delay line with linear interpolation, read before write (same as a Web Audio DelayNode).
struct Delay
{
    std::vector<float> buf;
    int w = 0, mask = 0;

    void prepare (int maxSamples)
    {
        int n = 1; while (n < maxSamples + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline float read (float delaySamples) const noexcept
    {
        const float rp = (float) w - delaySamples;
        const float fl = std::floor (rp);
        const int i0 = (int) fl;
        const float fr = rp - fl;
        const float a = buf[(size_t) (i0 & mask)], b = buf[(size_t) ((i0 + 1) & mask)];
        return a + (b - a) * fr;
    }
    inline void write (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
};

//==============================================================================
// State-variable filter (topology-preserving form). Cheap to retune every sample, which a moving wah needs.
struct Svf
{
    float ic1 = 0, ic2 = 0, lp = 0, bp = 0, k = 1;
    void reset() noexcept { ic1 = ic2 = lp = bp = 0; }
    inline void tick (float x, float fc, float q, double sr) noexcept
    {
        const float g = (float) std::tan (kPi * std::min ((double) fc, 0.45 * sr) / sr);
        k = 1.0f / q;
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        bp = v1; lp = v2;
    }
};

// First-order all-pass: the building block of phasers and the four-stage vibe.
struct AllPass1
{
    float x1 = 0, y1 = 0;
    void reset() noexcept { x1 = y1 = 0; }
    static float coef (float fc, double sr) noexcept
    {
        const float t = (float) std::tan (kPi * std::min ((double) fc, 0.45 * sr) / sr);
        return (t - 1.0f) / (t + 1.0f);
    }
    inline float tick (float x, float a) noexcept
    {
        const float y = a * x + x1 - a * y1;
        x1 = x; y1 = std::fabs (y) < 1.0e-20f ? 0.0f : y;
        return y1;
    }
};

//==============================================================================
// Octave generator for OCTA. The sub octave is a square wave that flips at each cycle of the played note, so it runs an
// octave below and stays locked to the string. Guitar notes are rich in harmonics, which would make it flip too often,
// so a small pitch tracker (autocorrelation on a decimated copy, run every 20 ms or so) sets a hold-off of most of a
// period between flips. Without a clear pitch (chords) the hold-off falls away and it behaves like an analogue octave box.
struct Octaver
{
    static constexpr int N = 1024, Hop = 256;
    Biquad dcb, lp1, lp2, env, subLP, band, upHP;
    float ring[N] {}, work[N] {};
    int w = 0, hop = 0, dec = 1, decCount = 0, sinceFlip = 0, holdOff = 0;
    double sr = 48000, dsr = 12000;
    float pkPos = 0, pkNeg = 0, rel = 0.001f, sq = 1.0f, envNow = 0;
    bool high = false;

    void prepare (double sampleRate)
    {
        sr = sampleRate; dec = std::max (1, (int) std::lround (sr / 12000.0)); dsr = sr / dec;
        dcb.set (Biquad::HP, sr, 45.0, -3.0); lp1.set (Biquad::LP, sr, 900.0, -3.0); lp2.set (Biquad::LP, sr, 600.0, -3.0); env.set (Biquad::LP, sr, 18.0, -6.0);
        subLP.set (Biquad::LP, sr, 900.0, -3.0); band.set (Biquad::HP, sr, 250.0, -3.0); upHP.set (Biquad::HP, sr, 90.0, -3.0);
        rel = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));
        reset();
    }
    void reset() noexcept
    {
        for (auto* q : { &dcb, &lp1, &lp2, &env, &subLP, &band, &upHP }) q->reset();
        std::fill (ring, ring + N, 0.0f); w = hop = decCount = sinceFlip = holdOff = 0;
        pkPos = pkNeg = envNow = 0; sq = 1.0f; high = false;
    }

    // Normalised autocorrelation of the last N decimated samples; returns the period in decimated samples, or 0.
    int trackPeriod() noexcept
    {
        double energy = 0;
        for (int i = 0; i < N; ++i) { work[i] = ring[(w + i) & (N - 1)]; energy += (double) work[i] * work[i]; }
        if (energy < 1.0e-7 * N) return 0;
        const int minLag = (int) (dsr / 1100.0), maxLag = std::min ((int) (dsr / 62.0), N / 2), W = N - maxLag;
        float r[N / 2 + 2] {};
        float best = 0;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double ac = 0, m = 0;
            for (int i = 0; i < W; ++i) { const double a = work[i], b = work[i + lag]; ac += a * b; m += a * a + b * b; }
            r[lag] = m > 0 ? (float) (2.0 * ac / m) : 0.0f;
            best = std::max (best, r[lag]);
        }
        if (best < 0.6f) return 0;
        int lag = minLag;
        while (lag <= maxLag && r[lag] > 0.0f) ++lag;
        for (; lag < maxLag; ++lag)
            if (r[lag] > 0.9f * best && r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1]) return lag;
        return 0;
    }

    // Returns the sub octave in sub and the octave up in up, both roughly at the level of the note.
    inline void tick (float x, float& sub, float& up) noexcept
    {
        const float t = (float) lp2.tick (lp1.tick (dcb.tick (x)));
        envNow = (float) env.tick (rect (t));
        if (++decCount >= dec)
        {
            decCount = 0;
            ring[w] = t; w = (w + 1) & (N - 1);
            if (++hop >= Hop) { hop = 0; const int per = trackPeriod(); holdOff = per > 0 ? (int) (0.7 * per * dec) : 0; }
        }
        const float rp = std::max (t, 0.0f), rn = std::max (-t, 0.0f);
        pkPos = rp > pkPos ? rp : pkPos + rel * (rp - pkPos);
        pkNeg = rn > pkNeg ? rn : pkNeg + rel * (rn - pkNeg);
        ++sinceFlip;
        if (! high && t > 0.5f * pkPos + 1.0e-5f && sinceFlip >= holdOff) { high = true; sq = -sq; sinceFlip = 0; }
        else if (high && t < -0.5f * pkNeg - 1.0e-5f) high = false;
        sub = (float) subLP.tick (sq * envNow * 2.4f);
        up = (float) upHP.tick (std::fabs ((float) band.tick (x)) - 0.64f * envNow) * 2.0f;
    }
};

//==============================================================================
// Non-linear stages (unity small-signal gain). Inputs are clamped to +-1 like a wave-shaper table.
// A stage is dead straight around zero, so quiet playing stays clean, then it bends, sooner on the positive side
// (a > 1 gives the negative side more room). D sets where the bend starts and p how sudden it is.
inline float knee (float x, float D, float p, float a) noexcept
{
    x = clampf (x, -1.0f, 1.0f);
    const float u = D * x, v = std::fabs (u) / (u >= 0.0f ? 1.0f : a);
    const auto is = [p] (float whole) { return std::fabs (p - whole) < 1.0e-6f; };   // the usual exponents skip the slow power functions
    if (is (2.0f)) return u / (D * std::sqrt (1.0f + v * v));
    if (is (1.5f)) { const float c = std::cbrt (1.0f + v * std::sqrt (v)); return u / (D * c * c); }
    if (is (3.0f)) return u / (D * std::cbrt (1.0f + v * v * v));
    if (is (4.0f)) return u / (D * std::sqrt (std::sqrt (1.0f + v * v * v * v)));
    return u / (D * std::pow (1.0f + std::pow (v, p), 1.0f / p));
}
inline float softLimit (float x) noexcept
{
    x = clampf (x, -1.0f, 1.0f);
    const float a = std::fabs (x);
    return a < 0.7f ? x : (x < 0 ? -1.0f : 1.0f) * (0.7f + 0.3f * std::tanh ((a - 0.7f) / 0.3f));
}

//==============================================================================
// Spring tank: two dispersive delay loops made of stretched all-pass chains.
struct SpringLoop
{
    static constexpr int M = 56;
    std::vector<float> xs, ys, ring;
    int K = 6, Dn = 100, w = 0, ki = 0;
    float lp = 0, g = -0.5f, seconds = 0.04f;

    void prepare (double sr, float delaySeconds)
    {
        seconds = delaySeconds;
        K = std::max (1, (int) std::lround (sr / 8600.0));
        const float a = 0.62f;
        const int gd = (int) std::lround ((double) (M * K) * (1.0 - a) / (1.0 + a));
        Dn = std::max (8, (int) std::lround (delaySeconds * sr) - gd);
        xs.assign ((size_t) (M * K), 0.0f); ys.assign ((size_t) (M * K), 0.0f); ring.assign ((size_t) Dn, 0.0f);
        w = ki = 0; lp = 0;
    }
    void setDecay (float decaySeconds) noexcept { g = -std::pow (10.0f, -3.0f * seconds / decaySeconds); }
    void clear() noexcept { std::fill (xs.begin(), xs.end(), 0.0f); std::fill (ys.begin(), ys.end(), 0.0f); std::fill (ring.begin(), ring.end(), 0.0f); lp = 0; }

    inline float tick (float in) noexcept
    {
        const float a = 0.62f;
        lp += 0.55f * (ring[(size_t) w] - lp);
        float v = in + g * lp;
        float* px = xs.data() + ki; float* py = ys.data() + ki;
        for (int m = 0; m < M; ++m, px += K, py += K)
        {
            const float y = a * v + *px - a * *py;
            *px = v; *py = y; v = y;
        }
        if (std::fabs (v) < 1e-20f) v = 0.0f;
        ring[(size_t) w] = v;
        if (++w >= Dn) w = 0;
        if (++ki >= K) ki = 0;
        return v;
    }
};

struct SpringTank
{
    SpringLoop a, b;
    Biquad lp1, lp2, hp;

    void prepare (double sr)
    {
        a.prepare (sr, 0.0403f); b.prepare (sr, 0.0531f);
        lp1.set (Biquad::LP, sr, 3900.0, qdb (0.707f)); lp2 = lp1; hp.set (Biquad::HP, sr, 140.0, qdb (0.707f));
        lp1.reset(); lp2.reset(); hp.reset();
    }
    void setDecay (float seconds) noexcept { a.setDecay (seconds); b.setDecay (seconds); }
    void clear() noexcept { a.clear(); b.clear(); lp1.reset(); lp2.reset(); hp.reset(); }
    inline float tick (float in) noexcept
    {
        const float v = a.tick (in) + 0.85f * b.tick (in);
        return (float) hp.tick (lp2.tick (lp1.tick (v)));
    }

    // Gain that gives the tank's impulse response unit energy, as in the browser version.
    static float unitEnergyGain (double sr, float decaySeconds)
    {
        SpringTank t; t.prepare (sr); t.setDecay (decaySeconds);
        const int len = (int) (sr * std::min (4.4, (double) decaySeconds * 1.25 + 0.4));
        double e = 0;
        for (int n = 0; n < len; ++n) { const double y = t.tick (n == 0 ? 1.0f : 0.0f); e += y * y; }
        return e > 0 ? (float) (1.0 / std::sqrt (e)) : 0.0f;
    }
};

// Small deterministic generator shared with the browser version (mulberry32).
struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t seed) : s (seed) {}
    double next() noexcept
    {
        s += 0x6D2B79F5u;
        uint32_t t = (s ^ (s >> 15)) * (1u | s);
        t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
        return (double) (t ^ (t >> 14)) / 4294967296.0;
    }
};

// Plate / hall impulse response: decaying noise that darkens over time.
inline std::vector<float> roomIR (double sr, float decay, bool hall, uint32_t seed)
{
    const int len = (int) (sr * ((double) decay * 1.15 + 0.1));
    std::vector<float> out ((size_t) std::max (len, 1), 0.0f);
    Rng rnd (seed);
    double lp = 0;
    const double c0 = hall ? 0.5 : 0.85, c1 = hall ? 0.07 : 0.2, build = hall ? 0.035 : 0.004;
    for (int n = 0; n < len; ++n)
    {
        const double t = n / sr, c = c0 + (c1 - c0) * std::min (1.0, t / (double) decay);
        lp += c * ((rnd.next() * 2.0 - 1.0) - lp);
        out[(size_t) n] = (float) (lp * std::exp (-6.9 * t / (double) decay) * (1.0 - std::exp (-t / build)));
    }
    Biquad hp; hp.set (Biquad::HP, sr, hall ? 160.0 : 220.0, qdb (0.707f));
    double e = 0;
    for (auto& v : out) { v = (float) hp.tick (v); e += (double) v * v; }
    const float g = e > 0 ? (float) (1.0 / std::sqrt (e)) : 0.0f;
    for (auto& v : out) v *= g;
    return out;
}

// A cabinet impulse response from a file, made ready to replace the built-in cabinet: leading silence cut (anything quieter than
// 60 dB below the peak), the length capped at one second, and the level set so the IR plays as loud as the built-in cabinet.
// Level: the average power gain over 150 Hz to 4.5 kHz, on a log frequency scale, is brought to 0 dB, which is where the built-in
// cabinets sit (-0.4 to +0.8 dB). The usual peak or energy normalisation leaves a typical cabinet IR 10 dB or more below the
// built-in cabinet and makes the level depend on how much low end the IR has. The web page runs the same code (prepareCabIR).
inline std::vector<float> prepareCabIR (const float* ir, int n, double sr)
{
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = std::max (peak, std::fabs (ir[i]));
    if (n <= 0 || peak <= 1.0e-9f) return { 1.0f };
    int start = 0;
    while (start < n && std::fabs (ir[start]) < peak * 1.0e-3f) ++start;
    const int len = std::min (n - start, (int) sr);
    std::vector<float> out (ir + start, ir + start + len);

    const int bands = 64;
    double power = 0.0;
    for (int k = 0; k < bands; ++k)
    {
        const double f = 150.0 * std::pow (4500.0 / 150.0, (k + 0.5) / bands), w = 2.0 * kPi * f / sr;
        double re = 0.0, im = 0.0;
        for (int i = 0; i < len; ++i) { re += out[(size_t) i] * std::cos (w * i); im -= out[(size_t) i] * std::sin (w * i); }
        power += re * re + im * im;
    }
    power /= bands;
    const float g = power > 1.0e-12 ? (float) (1.0 / std::sqrt (power)) : 1.0f;
    for (auto& v : out) v *= g;
    return out;
}

// In-place radix-2 FFT on interleaved re/im (size a power of two).
inline void fftInPlace (std::vector<float>& re, std::vector<float>& im, bool inverse) noexcept
{
    const int n = (int) re.size();
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap (re[(size_t) i], re[(size_t) j]); std::swap (im[(size_t) i], im[(size_t) j]); }
    }
    for (int len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * kPi / len * (inverse ? 1.0 : -1.0);
        const double wr0 = std::cos (ang), wi0 = std::sin (ang);
        for (int i = 0; i < n; i += len)
        {
            double wr = 1.0, wi = 0.0;
            for (int k = 0; k < len / 2; ++k)
            {
                const size_t u = (size_t) (i + k), v = (size_t) (i + k + len / 2);
                const float xr = (float) (re[v] * wr - im[v] * wi), xi = (float) (re[v] * wi + im[v] * wr);
                re[v] = re[u] - xr; im[v] = im[u] - xi; re[u] += xr; im[u] += xi;
                const double t = wr * wr0 - wi * wi0; wi = wr * wi0 + wi * wr0; wr = t;
            }
        }
    }
}

// TUNE: half a tone per step, -12 to +12. The knob value 0.5 is 0.
inline int semitonesOf (float v) noexcept { return (int) std::lround ((std::min (std::max (v, 0.0f), 1.0f) - 0.5f) * 24.0f); }

// TUNE's pitch shifter, at the very front, so the amp and everything after it hear the guitar already retuned.
// One read head runs through a short delay line at the speed the new pitch needs. When it reaches the end of its range it
// splices back (or forward) by about one window, to the spot where the waveform lines up best with where it is now
// (normalised cross-correlation), with a 4 ms crossfade. Chords stay chords (no pitch detection), splices land in phase,
// and the delay is about 16 ms on average. On a six-note chord 91 to 99% of the sound lands on the new notes (-12 to +2). At 0 it is out of the signal path altogether.
struct PitchShift
{
    std::vector<float> buf; int mask = 0, w = 0, L = 192, xf = 0, step = 1;
    double d = 0.0, dOld = 0.0, dMin = 0.0, dMax = 0.0, range = 0.0, ratio = 1.0;
    float mix = 0.0f, mixTarget = 0.0f, mixStep = 0.001f;
    void prepare (double sr)
    {
        L = std::max (16, (int) (0.004 * sr));          // crossfade and correlation window
        range = 0.024 * sr;                               // two periods of the low E: a shorter range splices chords badly
        dMin = L + 4.0; dMax = dMin + range;
        step = std::max (1, (int) (sr / 48000.0));         // the search looks at about 48k points a second, at any rate
        int size = 1; while (size < (int) (dMax + range) + L + 16) size <<= 1;
        buf.assign ((size_t) size, 0.0f); mask = size - 1;
        mixStep = (float) (1.0 / (0.02 * sr));
        clear();
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; d = dOld = dMin + 0.5 * range; xf = 0; mix = mixTarget; }
    void setSemitones (int st) noexcept
    {
        if (st != 0) ratio = std::pow (2.0, st / 12.0);
        mixTarget = st != 0 ? 1.0f : 0.0f;
    }
    float at (int back) const noexcept { return buf[(size_t) ((w - back) & mask)]; }
    float tap (double delay) const noexcept
    {
        const double pos = (double) w - delay + (double) (mask + 1);
        const int i0 = (int) pos; const float fr = (float) (pos - i0);
        const float a = buf[(size_t) (i0 & mask)], b = buf[(size_t) ((i0 + 1) & mask)];
        return a + fr * (b - a);
    }
    // the new head goes about one range back (or forward), to where the next L samples look most like the old head's
    void splice() noexcept
    {
        const int from = (int) d;
        const bool back = d > dMax;
        const int kLo = (int) (0.5 * range), kHi = (int) range;
        double best = -1.0e30; int bestK = kHi;
        for (int k = kLo; k <= kHi; k += step)
        {
            const int to = back ? from - k : from + k;
            double c = 0.0, e = 1.0e-12;
            for (int j = 0; j < L; j += step) { const float b = at (to - j); c += (double) at (from - j) * b; e += (double) b * b; }
            const double score = c / std::sqrt (e);
            if (score > best) { best = score; bestK = k; }
        }
        dOld = d;
        d = back ? d - bestK : d + bestK;
        xf = L;
    }
    float tick (float x) noexcept
    {
        buf[(size_t) w] = x;
        float out = x;
        if (mix > 0.0f || mixTarget > 0.0f)
        {
            const double move = 1.0 - ratio;
            d += move; dOld += move;
            if (xf == 0 && (d > dMax || d < dMin)) splice();
            float y = tap (d);
            if (xf > 0) { const float a = (float) xf / (float) L; y += a * (tap (dOld) - y); --xf; }
            mix = mixTarget > mix ? std::min (mixTarget, mix + mixStep) : std::max (mixTarget, mix - mixStep);
            out = x + mix * (y - x);
        }
        w = (w + 1) & mask;
        return out;
    }
};

// Octave up for the shimmer. Short-time spectrum, every bin k moves to bin 2k with its phase doubled, which keeps each
// partial phase-continuous from frame to frame, so the octave is a steady, clean tone (no grain warble).
// The bin in between takes the mean magnitude and the doubled phase plus pi (neighbouring bins of one partial differ by pi).
// About 85 ms of latency (4096 at 44.1/48 kHz), which inside a reverb only acts as pre-delay. Junk is about 40 dB under the octave.
struct OctaveShift
{
    int N = 4096, H = 512, fill = 0;
    float gain = 1.0f;
    std::vector<float> in, out, win, re, im, yr, yi;
    void prepare (double sr)
    {
        N = sr > 140000 ? 16384 : (sr > 70000 ? 8192 : 4096); H = N / 8;
        in.assign ((size_t) N, 0.0f); out.assign ((size_t) N, 0.0f); win.resize ((size_t) N);
        re.assign ((size_t) N, 0.0f); im.assign ((size_t) N, 0.0f); yr.assign ((size_t) N, 0.0f); yi.assign ((size_t) N, 0.0f);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / N));
        gain = (1.0f / 3.0f) * 0.871f / (float) N;   // Hann twice at 8x overlap sums to 3; 0.871 (-1.2 dB) brings the octave to the input's level
        fill = 0;
    }
    void clear() { std::fill (in.begin(), in.end(), 0.0f); std::fill (out.begin(), out.end(), 0.0f); fill = 0; }
    float tick (float x) noexcept
    {
        in[(size_t) (N - H + fill)] = x;
        const float y = out[(size_t) fill];
        if (++fill == H) { fill = 0; frame(); }
        return y;
    }
    void frame() noexcept
    {
        for (int i = 0; i < N; ++i) { re[(size_t) i] = in[(size_t) i] * win[(size_t) i]; im[(size_t) i] = 0.0f; }
        fftInPlace (re, im, false);
        std::fill (yr.begin(), yr.end(), 0.0f); std::fill (yi.begin(), yi.end(), 0.0f);
        const int half = N / 2;
        for (int k = 1; 2 * k + 1 < half; ++k)
        {
            const float ar = re[(size_t) k], ai = im[(size_t) k];
            const float ma = std::sqrt (ar * ar + ai * ai);
            if (ma < 1.0e-12f) continue;
            const float mb = std::sqrt (re[(size_t) k + 1] * re[(size_t) k + 1] + im[(size_t) k + 1] * im[(size_t) k + 1]);
            const float ur = ar / ma, ui = ai / ma, dr = ur * ur - ui * ui, di = 2.0f * ur * ui;   // unit phasor, doubled
            yr[(size_t) (2 * k)] = ma * dr; yi[(size_t) (2 * k)] = ma * di;
            const float mm = 0.5f * (ma + mb);
            yr[(size_t) (2 * k + 1)] = -mm * dr; yi[(size_t) (2 * k + 1)] = -mm * di;
        }
        for (int k = 1; k < half; ++k) { yr[(size_t) (N - k)] = yr[(size_t) k]; yi[(size_t) (N - k)] = -yi[(size_t) k]; }
        fftInPlace (yr, yi, true);
        for (int i = 0; i < N; ++i) out[(size_t) i] += yr[(size_t) i] * win[(size_t) i] * gain;
        std::copy (out.begin() + H, out.end(), out.begin()); std::fill (out.end() - H, out.end(), 0.0f);
        std::copy (in.begin() + H, in.end(), in.begin());
    }
};

// The shimmer's own reverb: an 8-line feedback delay network behind four short diffusers. No early reflections, an even,
// dense tail, and 0.25 ms of slow modulation: enough to soften and widen the octaves, while 1 ms would smear them off pitch.
struct ShimmerVerb
{
    static constexpr int K = 8;
    std::vector<float> line[K]; int len[K] {}, mask[K] {}, w[K] {};
    float g[K] {}, lp[K] {}, damp = 0.3f, modPh[K] {}, modInc[K] {}, modDepth = 0.0f;
    std::vector<float> ap[4]; int apLen[4] {}, apW[4] {};
    double sr = 48000.0;
    void prepare (double rate)
    {
        sr = rate;
        static const float ms[K] = { 43.7f, 51.1f, 59.3f, 67.9f, 75.1f, 83.3f, 91.7f, 101.3f };
        static const float hz[K] = { 0.11f, 0.17f, 0.13f, 0.23f, 0.19f, 0.29f, 0.07f, 0.31f };
        modDepth = (float) (0.00025 * sr);
        for (int k = 0; k < K; ++k)
        {
            len[k] = (int) (ms[k] * 0.001 * sr);
            int size = 1; while (size < len[k] + (int) modDepth * 2 + 4) size <<= 1;
            line[k].assign ((size_t) size, 0.0f); mask[k] = size - 1; w[k] = 0; lp[k] = 0.0f;
            modPh[k] = 0.7f * (float) k; modInc[k] = (float) (2.0 * kPi * hz[k] / sr);
        }
        static const float apMs[4] = { 4.77f, 3.59f, 12.73f, 9.31f };
        for (int i = 0; i < 4; ++i) { apLen[i] = std::max (1, (int) (apMs[i] * 0.001 * sr)); ap[i].assign ((size_t) apLen[i], 0.0f); apW[i] = 0; }
        setDecay (4.0f, 7000.0f);
    }
    void setDecay (float t60, float dampHz)
    {
        for (int k = 0; k < K; ++k) g[k] = (float) std::pow (10.0, -3.0 * len[k] / (t60 * sr));
        setDamp (dampHz);
    }
    void setDamp (double dampHz) { damp = (float) std::exp (-2.0 * kPi * dampHz / sr); }
    void clear()
    {
        for (int k = 0; k < K; ++k) { std::fill (line[k].begin(), line[k].end(), 0.0f); lp[k] = 0.0f; }
        for (int i = 0; i < 4; ++i) std::fill (ap[i].begin(), ap[i].end(), 0.0f);
    }
    void tick (float x, float& outL, float& outR) noexcept
    {
        for (int i = 0; i < 4; ++i)
        {
            float& d = ap[i][(size_t) apW[i]];
            const float y = d - 0.7f * x; d = x + 0.7f * y; x = y;
            if (++apW[i] >= apLen[i]) apW[i] = 0;
        }
        float o[K], sum = 0.0f;
        for (int k = 0; k < K; ++k)
        {
            modPh[k] += modInc[k]; if (modPh[k] > 2.0f * (float) kPi) modPh[k] -= 2.0f * (float) kPi;
            const float pos = (float) w[k] - ((float) len[k] - modDepth * (1.0f + std::sin (modPh[k]))) + (float) (mask[k] + 1);
            const int i0 = (int) pos; const float fr = pos - (float) i0;
            const float a = line[k][(size_t) (i0 & mask[k])], b = line[k][(size_t) ((i0 + 1) & mask[k])];
            const float v = (a + fr * (b - a)) * g[k];
            lp[k] = v + damp * (lp[k] - v); o[k] = lp[k]; sum += o[k];
        }
        outL = 0.5f * (o[0] - o[2] + o[4] - o[6]); outR = 0.5f * (o[1] - o[3] + o[5] - o[7]);
        const float hh = sum * (2.0f / K);   // Householder feedback
        for (int k = 0; k < K; ++k)
        {
            line[k][(size_t) w[k]] = o[k] - hh + ((k & 1) ? -0.5f * x : 0.5f * x);
            w[k] = (w[k] + 1) & mask[k];
        }
    }
};

// SHIMMER: a soft hall with the octave growing out of its tail. The dry signal only feeds the reverb; the octave shifter sits
// in the feedback path, so the first octave blooms in slowly behind the note instead of sounding as a clear copy, and the
// next octave up is much quieter again. Band-limited before the shifter (300 Hz to 3.5 kHz) and after it (5 kHz), so the
// octaves stay warm and never glassy, and sound the same at any sample rate.
struct Shimmer
{
    OctaveShift oct; ShimmerVerb verb;
    Biquad hp, lpIn, lpOut;
    float prev = 0, fb = 0.4f;
    void prepare (double sr)
    {
        oct.prepare (sr); verb.prepare (sr); rate = sr; tone = 0.5f; dampHz = 5000.0;
        hp.set (Biquad::HP, sr, 300.0, -3.0); lpIn.set (Biquad::LP, sr, kLpIn, -3.0); lpOut.set (Biquad::LP, sr, kLpOut, -3.0);
        clear();
    }
    static constexpr double kLpIn = 3500.0, kLpOut = 5000.0;
    double rate = 48000.0, dampHz = 5000.0; float tone = 0.5f;
    // S.TONE: 0 is dark (the octave rolled off from about 2 kHz), 0.5 is the default, 1 is bright (to about 11 kHz).
    void setTone (float t)
    {
        if (std::fabs (t - tone) < 1.0e-3f) return;
        tone = t;
        const double out = kLpOut * std::pow (2.0, (t - 0.5) * 2.4);
        lpIn.set (Biquad::LP, rate, out * (kLpIn / kLpOut), -3.0); lpOut.set (Biquad::LP, rate, out, -3.0);
        dampHz = out; verb.setDamp (out);
    }
    void clear() { oct.clear(); verb.clear(); hp.reset(); lpIn.reset(); lpOut.reset(); prev = 0.0f; }
    // decay is the ROOM DECAY knob, 0 to 1
    void setDecay (float decay) { verb.setDecay (3.0f + 7.0f * decay, (float) dampHz); fb = kFb0 + kFb1 * decay; }
    static constexpr float kFb0 = 0.42f, kFb1 = 0.15f, kDry = 0.7f;
    void tick (float x, float& outL, float& outR) noexcept
    {
        const float up = (float) lpOut.tick (oct.tick ((float) lpIn.tick (hp.tick (prev))));
        verb.tick (kDry * x + fb * up, outL, outR);
        prev = std::tanh (0.5f * (outL + outR));
    }
};

// Calibration builds may rewrite the voicings while they fit them.
#ifdef KAHOL_CALIBRATE
 #define KAHOL_TUNABLE static inline
#else
 #define KAHOL_TUNABLE static const
#endif

//==============================================================================
struct Voicing
{
    // D: where a stage starts to bend (higher is sooner), p: how sudden the bend is, a: how lopsided (1 is even)
    float hp, brightF, preMid, D1, p1, a1, scoopF, scoopQ, scoopDb, bassF, midF, trebF, D2, p2, sag, trim, pre0, pow0;
    float cHp, cHpQ, cResF, cResDb, cDipF, cDipDb, cPkF, cPkDb, cLp;
    // extra preamp stages of a high-gain amp: coupling high-pass, band limit, gain, then another stage
    float pmF = 800, c1 = 0, l1 = 0, g2 = 0, D1b = 0, p1b = 2, a1b = 1, c2 = 0, l2 = 0, g3 = 0, D1c = 0, p1c = 2, a1c = 1;
};
// Overdrive pedal curves (D, p, a as above).
struct PedalTune { float amberD = 2.2f, amberP = 2, amberA = 1.4f, duoD = 2.0f, duoP = 2, duoA = 1.15f, gritD = 2.2f, gritP = 2, gritA = 1.5f; };
static const PedalTune kPedal;
KAHOL_TUNABLE Voicing kVox[kNumVox] = {
    { 72, 2100, 0,  4.0f, 1.5f, 1.5f, 480, .55f, -6.5f, 110, 500, 3200, 2.4f, 3, .5f, 2.49f, .3924f, 2.2f,     75, .9f, 95, 2.2f, 420, -2.5f, 2200, 1.5f, 4300 },
    { 48, 2400, 0,  5.0f, 1.5f, 1.5f, 600, .6f,  -4,  95, 650, 3600, 2.2f, 4, .3f, 4.70f, .2774f, 1.581f,   68, .8f, 112, 0.5f, 350, -1.5f, 2600, 2, 5000 },
    { 76, 2200, 3, 12.0f, 1.5f, 1.5f, 550, .6f,  -5, 120, 750, 3000, 2.2f, 3, .5f, 1.9f, .7311f, 1.265f,   85, 1.0f, 125, 2.5f, 450, -2, 2900, 4, 4700 },
    { 70, 1800, 4,  3.0f, 2, 1.5f, 650, .6f,  -4, 110, 800, 3200, 2.3f, 3, .5f, 1.0f, 1.2f, 1.265f,   82, 1.15f, 118, 4.5f, 420, -3, 2700, 3.0f, 4700,
      900, 110, 7500, 0.5f, 5.0f, 1.5f, 2.0f, 40, 6500, 9.0f, 3.0f, 3, 1.5f },
    // RAZOR: tight and fast, with aggressive upper mids and only a light scoop. A mid push and a high coupling cut ahead of the gain stages
    // keep the lows from flubbing; harder power stage, little sag.
    { 95, 2400, 6,  3.5f, 2, 1.3f, 500, .7f, -2.5f, 100, 750, 3500, 2.0f, 4, .25f, 1.0f, 1.2f, 1.265f,   90, 1.2f, 105, 4.0f, 450, -3.5f, 2900, 3.5f, 5200,
      1000, 160, 10000, 0.6f, 6.0f, 1.5f, 1.5f, 80, 10000, 4.0f, 3.5f, 1.5f, 1.3f },
    // IRON: more gain, a deep mid scoop and a loose, heavy low end with more sag.
    { 60, 2000, 2,  3.0f, 2, 1.6f, 500, .55f, -7, 90, 650, 3000, 2.4f, 3, .45f, 1.0f, 1.2f, 1.265f,   78, 1.25f, 95, 5.5f, 400, -3.5f, 2500, 3.0f, 4500,
      800, 90, 9000, 0.7f, 7.0f, 1.5f, 1.7f, 80, 9000, 6.0f, 4.0f, 1.5f, 1.4f },
    // VELVET: a singing lead amp. Mid-forward, rounder top, soft power stage with lots of sag, so the notes bloom and hold.
    { 80, 1600, 6,  3.0f, 2, 1.4f, 600, .6f, -1.5f, 120, 900, 2800, 2.0f, 2, .6f, 1.0f, 1.2f, 1.265f,   85, 1.0f, 110, 3.0f, 450, -2, 2400, 2.0f, 4200,
      850, 120, 7500, 0.5f, 5.0f, 1.5f, 1.5f, 70, 7500, 3.0f, 4.0f, 1.5f, 1.4f },
    // the Dark Side's STACK: STACK's own circuit and cabinet, a slightly higher coupling cut ahead of the gain stages and a hotter third stage
    { 70, 1800, 4,  3.0f, 2, 1.5f, 650, .6f,  -4, 110, 800, 3200, 2.3f, 3, .5f, 1.0f, 1.2f, 1.265f,   82, 1.15f, 118, 4.5f, 420, -3, 2700, 3.0f, 4700,
      900, 130, 9500, 0.5f, 5.0f, 1.5f, 1.6f, 75, 9500, 7.5f, 3.0f, 1.5f, 1.4f }
};

// Touch and headroom of each circuit. These make the amps follow the pick: a high-headroom feel where light playing already
// moves the amp and the breakup grows with how hard you dig in, instead of arriving all at once.
//  emphDb, emphF: low end taken out ahead of the gain stages and put back after them (flat for quiet playing). Chords stay clear
//                 when pushed, because the bass no longer drives the clipping and smears the upper notes.
//  even:          the slight curve of a real triode, so soft picking already gets a trace of second harmonic and grows with touch
//  bias:          grid conduction. Hard picks shift the working point of the first stage for a moment, so the attack spits and
//                 the note opens up again as it decays. biasRel is how fast it recovers, in seconds.
//  head:          power stage headroom (above 1 bends later), p2: how gradual the power stage bend is, sagK: scales the voicing's sag
//  touchK, touchDb: pick response. How hard the last pick was (held for a moment, so a ringing note keeps its drive) sets the
//                 drive into the gain stages: digging in gives the full gain, lighter playing up to touchDb less, so the amp
//                 cleans up under the fingers. touchComp: how much of that is given back after the stages (1 keeps quiet playing
//                 at the same level, 0 lets lighter playing also be quieter, as on a high-gain amp turned down on the guitar).
struct Touch { float emphDb, emphF, even, bias, biasRel, head, p2, sagK, touchK, touchDb, touchComp; };
KAHOL_TUNABLE Touch kTouch[kNumVox] = {
    { 5.0f, 320, 0.13f, 0.45f, 0.060f, 1.30f, 2.0f, 0.65f, 0.25f, -4.0f, 1.0f },   // GLASS
    { 5.0f, 300, 0.13f, 0.45f, 0.070f, 1.30f, 2.5f, 0.70f, 0.25f, -4.0f, 1.0f },   // HEAD
    { 4.0f, 300, 0.12f, 0.40f, 0.070f, 1.20f, 2.0f, 0.70f, 0.35f, -6.0f, 0.8f },   // EDGE
    { 3.0f, 280, 0.09f, 0.35f, 0.080f, 1.15f, 2.5f, 0.75f, 0.40f, -7.0f, 0.4f },   // STACK
    { 2.0f, 260, 0.03f, 0.30f, 0.050f, 1.10f, 3.0f, 0.80f, 0.40f, -7.0f, 0.3f },   // RAZOR
    { 2.5f, 260, 0.04f, 0.30f, 0.090f, 1.15f, 2.5f, 0.80f, 0.40f, -7.0f, 0.3f },   // IRON
    { 3.0f, 280, 0.06f, 0.35f, 0.100f, 1.20f, 2.0f, 0.80f, 0.35f, -5.0f, 0.6f },   // VELVET
    { 2.5f, 270, 0.04f, 0.32f, 0.070f, 1.12f, 2.5f, 0.80f, 0.40f, -7.0f, 0.35f }   // DARK STACK
};

// Clarity of the Dark Side circuits. The gain stages get a tight signal, and what they would smear goes around them:
//  gainDb:        extra drive into the second stage, on top of the voicing
//  tightF:        cut after the last gain stage. It takes out the rumble two notes make between them; the real lows come from the body path
//  bodyF, bodyG, body: the lows of the first stage, driven gently on their own (bodyG) and added back (body)
//  airDb:         top end of the power stage, so the detail the gain stages make is heard. A real high-gain head measured this much brighter
//  clean:         the note as it was before the driven stages, mixed under the distortion. It carries the pick and the single notes of a chord
struct Clear { float gainDb, tightF, bodyF, bodyG, body, clean, airDb; };
KAHOL_TUNABLE Clear kClear[4] = {
    { 5.0f,  95, 100, 3.0f, 1.40f, 0.55f, 3.0f },   // RAZOR
    { 4.0f,  80, 105, 2.5f, 1.00f, 0.60f, 3.0f },   // IRON
    { 4.0f,  90, 105, 3.0f, 1.50f, 0.60f, 2.5f },   // VELVET
    { 5.0f,  90,  95, 3.0f, 1.80f, 0.55f, 3.0f }    // DARK STACK
};

// One gain stage with grid conduction and the triode curve. x is the stage input, bias the follower state.
inline float tubeStage (float x, float D, float p, float a, float even, float biasAmt, float& bias, float att, float rel) noexcept
{
    const float over = std::max (0.0f, D * x - 0.5f);                      // how far the positive swing drives the grid past the bend
    bias += (over > bias ? att : rel) * (over - bias);
    const float sh = biasAmt * bias / D;
    float y = knee (x - sh, D, p, a) - knee (-sh, D, p, a);                 // centred, so only the change of the working point is heard
    return y + even * D * y * y;                                            // DC from this is removed by the coupling filter after the preamp
}

// Test builds only: browsers add one 128-frame render quantum to every feedback cycle.
#ifdef KAHOL_TEST_BROWSER_CYCLE_LATENCY
 #define KAHOL_CYCLE(k, v) cycleDelay (k, v)
#else
 #define KAHOL_CYCLE(k, v) (v)
#endif

//==============================================================================
class Rig
{
public:
    // The front half (input, pedals, amps, cabinet) may run oversampled; the back half runs at the base rate.
    void prepare (double baseSampleRate, int oversampleFactor)
    {
        srB = baseSampleRate; srF = baseSampleRate * oversampleFactor; osFactor = std::max (1, oversampleFactor);
        slapDelay.prepare ((int) (srF * 1.0) + 16);
        tuneShift.prepare (srF);
        echoL.prepare ((int) (srB * 2.6) + 16); echoR.prepare ((int) (srB * 2.6) + 16);
        chorusDelay.prepare ((int) (srB * 0.03) + 16);
        tank.prepare (srB);
        octa.prepare (srF);
        openDrive.prepare (srF);
        springGain = springGainTable (srB);
       #ifdef KAHOL_TEST_BROWSER_CYCLE_LATENCY
        cycLen[0] = 128 * oversampleFactor; cycLen[1] = cycLen[2] = 128;
       #endif
        alphaF = 1.0f - std::exp (-(float) kSub / (0.02f * (float) srF));
        alphaB = 1.0f - std::exp (-(float) kSub / (0.02f * (float) srB));
        echoSlew = 1.0f - std::exp (-1.0f / (0.02f * (float) srB));
        slapSlew = 1.0f - std::exp (-1.0f / (0.02f * (float) srF));
        fadeStepF = 1.0f / (0.006f * (float) srF); fadeStepB = 1.0f / (0.006f * (float) srB);
        biasAtt = 1.0f - std::exp (-1.0f / (0.0015f * (float) srF));
        pickAtt = 1.0f - std::exp (-1.0f / (0.001f * (float) srF)); pickRel = 1.0f - std::exp (-1.0f / (0.25f * (float) srF));
        for (int a = 0; a < kNumVox; ++a)
        {
            amp[a].biasRel = 1.0f - std::exp (-1.0f / (kTouch[a].biasRel * (float) srF));
            amp[a].touchMinLn = kTouch[a].touchDb * 0.11512925f;   // dB to natural log of the gain
        }
        reset();
    }

    void reset()
    {
        snapF = snapB = true; subF = subB = 0;
        freshF = freshB = true; pedalSwap = effectSwap = false; pedalFade = effectFade = 1.0f;
        slapDelay.clear(); tuneShift.clear(); echoL.clear(); echoR.clear(); tank.clear(); chorusDelay.clear(); chorusPhase = 0;
        for (auto* q : allFrontFilters()) q->reset();
        for (auto* q : allBackFilters()) q->reset();
        for (auto& s : amp) s.bias = 0;
        pickEnv = 0;
        slapPhase = tremPhase = 0; slapCur = echoCur = -1.0f;
        cry.reset(); for (auto& st : phaseAp) st.reset(); for (auto& st : vibeAp) st.reset();
        cryPhase = phasePhase = vibePhase = 0; cryPosCur = 0.5f; phaseLast = 0; vibeLamp = 0.5f;
        octa.reset(); openDrive.clear();
        inPeak = outPeak = 0;
    }

    void setParams (const Params& p) noexcept { tgt = p; }
    double frontRate() const noexcept { return srF; }

    float takeInPeak() noexcept  { const float v = inPeak;  inPeak = 0;  return v; }
    float takeOutPeak() noexcept { const float v = outPeak; outPeak = 0; return v; }

    //==========================================================================
    void processFront (float* io, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (subF == 0) { updateFront(); followPedalOrder(); }
            if (++subF >= kSub) subF = 0;

            float x = io[i] * fInG;
            inPeak = std::max (inPeak, std::fabs (x));
            x = tuneShift.tick (x);

            // gate
            const float ge = (float) gateLP.tick (rect (x)) * 20.0f;
            if (fGateOn > 0.0f)
            {
                const float e = std::min (ge, 1.0f), t = clampf ((e - fGateLo) / (fGateHi - fGateLo), 0.0f, 1.0f);
                x *= t * t * (3.0f - 2.0f * t);
            }

            // the pedals, in the order the player put them in
            for (int place = 0; place < NumPedals; ++place) switch (pedalOrder[place])
            {
            case PedalOcta:
            // OCTA: sub octave and octave up blended with the dry note (see Octaver). Single notes track best.
            if (mOcta > 0.0f)
            {
                float sub, up;
                octa.tick (x, sub, up);
                const float y = fOctaDry * x + fOctaSub * sub + fOctaUp * up;
                x += mOcta * (y - x);
            }
            break;

            case PedalCry:
            // CRY: wah. POSITION is the rocker (heel dark, toe bright); AUTO rocks it on its own at SPEED.
            if (mCry > 0.0f)
            {
                float pos = fCryPos;
                if (bCryAuto > 0.0f)
                {
                    const float lfo = 0.5f - 0.5f * (float) std::cos (cryPhase);
                    pos = lerp (pos, lfo, bCryAuto);
                }
                cryPosCur += cryGlide * (pos - cryPosCur);
                cry.tick (x, expo (380.0f, 2300.0f, cryPosCur), fCryQ, srF);
                const float y = (cry.bp * cry.k * fCryRes + 0.18f * cry.lp) * fCryOut * lerp (2.4f, 1.0f, cryPosCur);   // a dark heel loses level, so it gets some back
                x += mCry * (y - x);
            }
            cryPhase += 2.0 * kPi * (double) fCryHz / srF; if (cryPhase > 2.0 * kPi) cryPhase -= 2.0 * kPi;
            break;

            case PedalLift:
            // LIFT
            if (mLift > 0.0f)
            {
                float y = x * fLiftG;
                if (bLiftGrit > 0.0f) y = lerp (y, knee (y, kPedal.gritD, kPedal.gritP, kPedal.gritA), bLiftGrit);
                x += mLift * (y * fLiftOut - x);
            }
            break;

            case PedalSweep:
            // SWEEP
            if (mSweep > 0.0f)
            {
                const float det = (float) sweepDet.tick (rect (x));
                const float v = std::tanh (2.2f * std::max (0.0f, std::min (det * fSweepSens, 1.0f)));
                if (++sweepTick >= osFactor)   // the filter follows the envelope once per base-rate sample, which is all it needs
                {
                    sweepTick = 0;
                    sweepLP.set (Biquad::LP, srF, (double) fSweepBase * std::pow (2.0, (double) (v * fSweepDepth) / 1200.0), fSweepQ);
                }
                const float y = (float) sweepLP.tick (x) * fSweepOut;
                x += mSweep * (y - x);
            }
            break;

            case PedalAmber:
            // AMBER
            if (mAmber > 0.0f)
            {
                float y = (float) amberPre.tick (x) * fAmberDrv;
                y = knee (y, kPedal.amberD, kPedal.amberP, kPedal.amberA);
                y = (float) amberTr.tick (amberLP.tick (amberPost.tick (y))) * fAmberOut;
                x += mAmber * (y - x);
            }
            break;

            case PedalDuo:
            // DUO
            if (mDuo > 0.0f)
            {
                // MID is a shaped curve, OPEN the simulated circuit; both run only while the switch glides between them
                float mid = 0.0f, open = 0.0f;
                if (bDuoOpen < 1.0f)
                {
                    mid = knee (clampf ((float) duoPre.tick (x) * fDuoDrv, -1.0f, 1.0f), kPedal.duoD, kPedal.duoP, kPedal.duoA);
                    mid = (float) duoFix.tick (qDuoTone.tick (duoPost.tick (mid))) * fDuoOut;
                }
                if (bDuoOpen > 0.0f) open = openDrive.tick (x) * fOpenOut;
                x += mDuo * (lerp (mid, open, bDuoOpen) - x);
            }
            break;

            case PedalPhase:
            // PHASE: four all-pass stages swept together, with regeneration for the vocal swirl.
            if (mPhase > 0.0f)
            {
                const float l = 0.5f - 0.5f * (float) std::cos (phasePhase);
                const float a = AllPass1::coef (expo (180.0f, 180.0f * fPhaseSpan, l), srF);
                float v = x + fPhaseFb * phaseLast;
                for (auto& st : phaseAp) v = st.tick (v, a);
                phaseLast = clampf (v, -2.0f, 2.0f);
                const float y = 0.5f * (x + v);
                x += mPhase * (y - x);
            }
            phasePhase += 2.0 * kPi * (double) fPhaseHz / srF; if (phasePhase > 2.0 * kPi) phasePhase -= 2.0 * kPi;
            break;

            case PedalVibe:
            // VIBE: four all-pass stages at spread frequencies, all moved by one lopsided lamp-like wave. CHORUS mixes in the dry
            // signal for the throb, VIBRATO plays the shifted signal alone.
            if (mVibe > 0.0f)
            {
                const float s = 0.5f + 0.5f * (float) std::sin (vibePhase);
                vibeLamp += (s > vibeLamp ? vibeRise : vibeFall) * (s - vibeLamp);
                const float m = std::pow (2.0f, fVibeOct * (vibeLamp - 0.5f));
                static constexpr float base[4] = { 95.0f, 290.0f, 720.0f, 1650.0f };
                float v = x;
                for (int k = 0; k < 4; ++k) v = vibeAp[k].tick (v, AllPass1::coef (base[k] * m, srF));
                const float y = lerp (0.92f * (x + v) * (1.0f - 0.12f * fVibeInt * vibeLamp), v, bVibeVib);
                x += mVibe * (y - x);
            }
            vibePhase += 2.0 * kPi * (double) fVibeHz / srF; if (vibePhase > 2.0 * kPi) vibePhase -= 2.0 * kPi;
            break;

            case PedalSlap:
            // SLAP
            if (mSlap > 0.0f)
            {
                if (slapCur < 0.0f) slapCur = fSlapTime;
                slapCur += slapSlew * (fSlapTime - slapCur);
                const float d = (slapCur + 0.0005f * (float) std::sin (slapPhase)) * (float) srF;
                const float w = (float) slapHP.tick (slapLP.tick (slapDelay.read (std::max (d, 1.0f))));
                slapDelay.write (x + fSlapFb * KAHOL_CYCLE (0, w));
                x += mSlap * fSlapWet * w;
            }
            slapPhase += 2.0 * kPi * 0.7 / srF; if (slapPhase > 2.0 * kPi) slapPhase -= 2.0 * kPi;
            break;

            default: break;
            }
            if (pedalFade < 1.0f || pedalSwap) x *= stepPedalFade();

            // amps
            {
                const float r = rect (x);
                pickEnv += (r > pickEnv ? pickAtt : pickRel) * (r - pickEnv);
            }
            const float pickLn = std::log (std::max (pickEnv, 1.0e-5f) * kPickRef);   // 0 at a firm pick, below 0 for lighter playing
            float sum = 0.0f;
            for (int a = 0; a < kNumVox; ++a)
            {
                AmpState& s = amp[a];
                if (s.level <= 1.0e-6f) continue;
                const Voicing& V = kVox[a];
                const Touch& T = kTouch[a];
                const float tLn = std::max (std::min (T.touchK * pickLn, 0.0f), s.touchMinLn);
                const float drive = std::exp (tLn), giveBack = std::exp (-T.touchComp * tLn);
                const bool multi = V.g2 > 0.0f;   // multi-stage amps take the touch at the gain control, the others at the first stage
                float y = (float) s.pm.tick (s.bright.tick (s.hp.tick (s.emphIn.tick (x)))) * s.pre * (multi ? 1.0f : drive);
                y = tubeStage (y, V.D1, V.p1, V.a1, T.even, T.bias, s.bias, biasAtt, s.biasRel);
                if (multi)
                {
                    if (a < 4)
                    {
                        y = knee ((float) s.l1.tick (s.c1.tick (y)) * s.g2 * drive, V.D1b, V.p1b, V.a1b);
                        y = (float) s.l2.tick (s.c2.tick (y));
                        if (s.lead > 0.0f) y = lerp (y, knee (y * s.g3, V.D1c, V.p1c, V.a1c), s.lead);   // third stage (STACK: LEAD only)
                    }
                    else
                    {
                        const Clear& C = kClear[a - 4];
                        const float lows = knee ((float) s.bodyLP.tick (y) * C.bodyG, 3.0f, 2.0f, 1.0f);
                        const float note = (float) s.l1.tick (s.c1.tick (y));
                        y = knee ((float) s.l2.tick (s.c2.tick (knee (note * s.g2 * drive, V.D1b, V.p1b, V.a1b))) * s.g3, V.D1c, V.p1c, V.a1c);
                        y = (float) s.tight.tick (y + C.clean * note) - C.body * lows;
                    }
                }
                y = (float) s.emphOut.tick (y) * giveBack;
                y = (float) s.deep.tick (s.treb.tick (s.mid.tick (s.bass.tick (s.scoop.tick (s.dc.tick (y)))))) * s.pow;
                const float env = (float) s.sagLP.tick (rect (y));
                y = knee (y * (1.0f - V.sag * T.sagK * env), V.D2 / T.head, T.p2, 1.0f);
                y = (float) s.pres.tick (y) * s.trim;
                if (bCab > 0.0f)
                {
                    const float c = (float) s.clp3.tick (s.clp2.tick (s.clp1.tick (s.cprox.tick (s.cpk.tick (s.cdip.tick (s.cres.tick (s.chp.tick (y))))))));
                    y = lerp (y, c, bCab);
                }
                sum += y * s.level;
            }
            io[i] = sum * fAmpLevel;
        }
    }

    //==========================================================================
    // Everything after the microphone. The effects run in the player's order, on two sides from the start: an effect that listens to
    // the whole signal (SQUEEZE, SPRING, CHORUS, ECHO) hears the middle of the two, so any of them can follow any other.
    // ROOM is a convolution the host wrapper owns, so the wrapper walks through the row like this for each block:
    //   beginBack();  processEffects (first, count, L, R, n) for each run of effects before and after ROOM;
    //   ROOM when its place comes;  processMaster.
    void beginBack() noexcept
    {
        if (freshB || ! std::equal (effectOrder, effectOrder + NumEffects, tgt.effects))
        {
            effectSwap = ! freshB && effectFade > 0.0f && audibleChange (effectOrder, tgt.effects, NumEffects, kEffectOn, cbB);
            if (! effectSwap) std::copy (tgt.effects, tgt.effects + NumEffects, effectOrder);
        }
        else effectSwap = false;
        freshB = false;

        std::copy (cfB, cfB + NF, cfStart); std::copy (cbB, cbB + NB, cbStart);
        subStart = subB; snapStart = snapB; backRan = false;
    }

    const unsigned char* effectRow() const noexcept { return effectOrder; }   // the order in use for this block

    // Runs `count` effects of the row from place `first`, in place. Called more than once in a block, every call sees the knobs move
    // through the block in the same way: the smoothing goes back to where the block began.
    void processEffects (int first, int count, float* L, float* R, int n) noexcept
    {
        const bool again = backRan;
        backRan = true;
        if (again)
        {
            std::copy (cfStart, cfStart + NF, cfB); std::copy (cbStart, cbStart + NB, cbB);
            subB = subStart; snapB = snapStart;
            if (! snapB) deriveBack (false, true);
        }

        for (int i = 0; i < n; ++i)
        {
            if (subB == 0) updateBack (again);
            if (++subB >= kSub) subB = 0;

            float l = L[i], r = R[i];
            for (int place = first; place < first + count; ++place) switch (effectOrder[place])
            {
            case FxSqueeze:
            // SQUEEZE: one detector for both sides, so the image stays put
            if (mComp > 0.0f)
            {
                const float e = std::min ((float) compDet.tick (rect (0.5f * (l + r))) * 4.0f, 1.0f);
                const float g = e <= fCompT ? 1.0f : std::pow (e / fCompT, fCompR);
                l += mComp * (l * g * fCompOut - l);
                r += mComp * (r * g * fCompOut - r);
            }
            break;

            case FxSway:
            // SWAY
            if (mTrem > 0.0f)
            {
                const float lfo = (float) std::sin (tremPhase);
                const float gl = fTremBase + fTremDl * lfo, gh = fTremBase + fTremDh * lfo;
                const float yl = (float) tremLo.tick (l) * gl + -(float) tremHi.tick (l) * gh;
                const float yr = (float) tremLoR.tick (r) * gl + -(float) tremHiR.tick (r) * gh;
                l += mTrem * (yl - l);
                r += mTrem * (yr - r);
            }
            tremPhase += 2.0 * kPi * (double) fTremHz / srB; if (tremPhase > 2.0 * kPi) tremPhase -= 2.0 * kPi;
            break;

            case FxSpring:
            // SPRING
            if (mSpring > 0.0f)
            {
                const float y = (float) qSpringTone.tick (tank.tick ((float) springSend.tick (0.5f * (l + r)))) * fSpringWet;
                l += mSpring * y;
                r += mSpring * y;
            }
            break;

            case FxChorus:
            // CHORUS: one delay, two taps swept by the same slow wave a quarter cycle apart, one tap to each side
            {
                const float x = 0.5f * (l + r);
                if (mChorus > 0.0f)
                {
                    const float s1 = (float) std::sin (chorusPhase), s2 = (float) std::cos (chorusPhase);
                    const float a = chorusDelay.read ((fChorusBase + fChorusDepth * s1) * (float) srB);
                    const float b = chorusDelay.read ((fChorusBase + fChorusDepth * s2) * (float) srB);
                    l += mChorus * fChorusWet * (a - fChorusDry * l);
                    r += mChorus * fChorusWet * (b - fChorusDry * r);
                }
                chorusDelay.write (x);
                chorusPhase += 2.0 * kPi * (double) fChorusHz / srB; if (chorusPhase > 2.0 * kPi) chorusPhase -= 2.0 * kPi;
            }
            break;

            case FxEcho:
            // ECHO
            if (mEcho > 0.0f)
            {
                const float x = 0.5f * (l + r);
                if (echoCur < 0.0f) echoCur = fEchoTime;
                echoCur += echoSlew * (fEchoTime - echoCur);
                const float d = std::max (echoCur * (float) srB, 1.0f);
                const float a = (float) echoLPL.tick (echoL.read (d)), b = (float) echoLPR.tick (echoR.read (d));
                const float af = KAHOL_CYCLE (1, a), bf = KAHOL_CYCLE (2, b);
                echoL.write (x + fEchoLL * af + fEchoRL * b);
                echoR.write (fEchoInR * x + fEchoRR * bf + fEchoLR * af);
                l += mEcho * fEchoWet * a; r += mEcho * fEchoWet * b;
            }
            break;

            default: break;   // ROOM: the wrapper's
            }
            L[i] = l; R[i] = r;
        }
    }

    // All the effects but ROOM in one go, for the tools that run the engine without the wrapper.
    void processBack (const float* in, float* L, float* R, int n) noexcept
    {
        std::copy (in, in + n, L); std::copy (in, in + n, R);
        beginBack();
        processEffects (0, NumEffects, L, R, n);
    }

    // Master volume and the output safety limiter.
    void processMaster (float* L, float* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            masterCur += masterSlew() * (fMaster - masterCur);
            if (effectFade < 1.0f || effectSwap)
            {
                effectFade = clampf (effectFade + (effectSwap ? -fadeStepB : fadeStepB), 0.0f, 1.0f);
                L[i] *= effectFade; R[i] *= effectFade;
            }
            L[i] = softLimit (L[i] * masterCur); R[i] = softLimit (R[i] * masterCur);
            outPeak = std::max (outPeak, std::max (std::fabs (L[i]), std::fabs (R[i])));
        }
    }

    // Values the wrapper needs for ROOM (smoothed on the back half's clock).
    float roomAmount() const noexcept    { return mRoom; }
    float roomWetGain() const noexcept   { return fRoomWet; }
    float roomPreSeconds() const noexcept { return fRoomPre; }

private:
    // A new order is taken over at once when nothing that sounds changes places. Otherwise the signal dips to silence for a few
    // milliseconds around the switch, so moving a pedal while a chord rings does not click.
    static bool audibleChange (const unsigned char* now, const unsigned char* next, int n, const int* on, const float* mix) noexcept
    {
        int j = 0;
        for (int i = 0; i < n; ++i)
        {
            if (mix[on[now[i]]] <= 0.0f) continue;
            while (j < n && mix[on[next[j]]] <= 0.0f) ++j;
            if (j >= n || next[j] != now[i]) return true;
            ++j;
        }
        return false;
    }

    // called once per control step
    void followPedalOrder() noexcept
    {
        if (freshF || ! std::equal (pedalOrder, pedalOrder + NumPedals, tgt.pedals))
        {
            pedalSwap = ! freshF && pedalFade > 0.0f && audibleChange (pedalOrder, tgt.pedals, NumPedals, kPedalOn, cbF);
            if (! pedalSwap) std::copy (tgt.pedals, tgt.pedals + NumPedals, pedalOrder);
        }
        else pedalSwap = false;
        freshF = false;
    }

    float stepPedalFade() noexcept
    {
        pedalFade = clampf (pedalFade + (pedalSwap ? -fadeStepF : fadeStepF), 0.0f, 1.0f);
        return pedalFade;
    }

   #ifdef KAHOL_TEST_BROWSER_CYCLE_LATENCY
    float cyc[3][1024] {}; int cycW[3] {}, cycLen[3] { 128, 128, 128 };
    inline float cycleDelay (int k, float v) noexcept { const float o = cyc[k][cycW[k]]; cyc[k][cycW[k]] = v; if (++cycW[k] >= cycLen[k]) cycW[k] = 0; return o; }
   #endif

    // The spring's normalisation depends only on the sample rate, so it is worked out once per rate.
    static std::vector<float> springGainTable (double sr)
    {
        static std::mutex mutex;
        static std::map<long, std::vector<float>> cache;
        const long key = std::lround (sr);
        const std::lock_guard<std::mutex> lock (mutex);
        const auto found = cache.find (key);
        if (found != cache.end()) return found->second;
        std::vector<float> table;
        for (int i = 0; i < kSpringPts; ++i)
            table.push_back (std::log (SpringTank::unitEnergyGain (sr, lerp (1.0f, 3.4f, (float) i / (kSpringPts - 1)))));
        cache[key] = table;
        return table;
    }
    // STACK: gain law of the first stage, and the level taken back as the stages saturate (fitted so loudness stays put)
    static constexpr float kStackGainK = 1.62f, kStackBright = 4.0f, kStackDeep = 5.5f, kStackTightHp = 130.0f;
    static float gainTable (const float* db, float gain) noexcept
    {
        const float pos = clampf (gain, 0.0f, 1.0f) * 5.0f; const int i = std::min ((int) pos, 4); const float t = pos - (float) i;
        return lerp (db[i], db[i + 1], t);
    }
    static float stackComp (float gain, float lead) noexcept
    {
        static const float crunchDb[6] = { 5.56f, 1.48f, -1.83f, -4.26f, -5.88f, -6.80f }, leadDb[6] = { -5.88f, -7.69f, -8.70f, -9.15f, -9.25f, -9.15f };
        return fromDb (lerp (gainTable (crunchDb, gain), gainTable (leadDb, gain), lead));
    }
    // Controls and level tables of the Dark Side amps (RAZOR, IRON, VELVET), in circuit order. compDb: level taken back over
    // GAIN 0 to 10 in steps of 2, fitted so the four sit at the loudness of STACK; sw1Db: correction while the first switch is on.
    struct HiGainCtl { int gain, bass, mid, treb, pres, master, sw1, sw2; float gainK; float compDb[6]; float sw1Db; };
   #ifdef KAHOL_CALIBRATE
    static inline HiGainCtl kHiGain[4] = {   // dev/render/calib_darkside.cpp rewrites these while it fits them
   #else
    static constexpr HiGainCtl kHiGain[4] = {
   #endif
        { razorGain,  razorBass,  razorMid,  razorTreble,  razorPres,  razorMaster,  razorTight, razorBright, 1.80f, { -5.12f, -8.18f, -10.12f, -11.24f, -11.84f, -12.14f },  0.01f },
        { ironGain,   ironBass,   ironMid,   ironTreble,   ironPres,   ironMaster,   ironScoop,  ironDeep,    1.85f, { -6.28f, -8.46f, -9.68f, -10.30f, -10.59f, -10.73f },  1.11f },
        { velvetGain, velvetBass, velvetMid, velvetTreble, velvetPres, velvetMaster, velvetLong, velvetWarm,  1.70f, { -1.31f, -4.18f, -6.20f, -7.54f, -8.36f, -8.83f }, -2.00f },
        { hstackGain, hstackBass, hstackMid, hstackTreble, hstackPres, hstackMaster, hstackTight, hstackBright, 1.85f, { -6.62f, -8.84f, -10.13f, -10.79f, -11.09f, -11.21f },  0.02f }
    };
    // Level given back after the touch and headroom changes (kTouch), over GAIN 0 to 10 in steps of 2, so every amp and every saved
    // sound plays at the loudness it had before. Measured with the plucked riff at -8 dBFS peak (dev/render/dynamics.cpp has the riff).
    static constexpr float kTouchLevelDb[kNumVox][6] = {
        {  0.03f,  0.05f, -0.02f, -0.20f, -0.23f,  0.72f },   // GLASS
        {  0.03f,  0.04f, -0.06f, -0.31f, -0.68f, -0.72f },   // HEAD
        {  0.53f,  0.67f,  0.57f,  0.25f, -0.10f, -0.08f },   // EDGE
        {  1.29f,  0.64f,  0.13f, -0.29f, -0.55f, -0.67f },   // STACK
        { -2.48f, -1.76f, -1.40f, -1.23f, -1.16f, -1.11f },   // RAZOR
        { -0.48f, -0.25f, -0.23f, -0.26f, -0.26f, -0.23f },   // IRON
        { -4.20f, -3.38f, -2.89f, -2.60f, -2.40f, -2.29f },   // VELVET
        { -1.81f, -1.46f, -1.30f, -1.23f, -1.20f, -1.15f }    // DARK STACK
    };
    static constexpr float kTouchStackLeadDb[6] = { -2.38f, -1.75f, -1.19f, -0.72f, -0.47f, -0.38f };   // added while STACK is in LEAD
    // Volts of the OPEN circuit to engine level, over GAIN 0 to 10 in steps of 2 (dev/render/open_drive.cpp prints it).
    static constexpr float kOpenLevelDb[6] = { -24.66f, -24.33f, -24.40f, -25.06f, -26.57f, -28.87f };
    static float edgeComp (float gain) noexcept
    {
        static const float db[6] = { 0.13f, 0.45f, 1.17f, 2.30f, 3.49f, 4.40f };
        return fromDb (gainTable (db, gain));
    }
    static constexpr int kSub = 16;
    static constexpr float kPickRef = 4.0f;   // 1 / (-12 dBFS): a pick this strong at the amp input gets the full gain
    static constexpr int kSpringPts = 5;

    struct AmpState
    {
        Biquad hp, bright, pm, dc, scoop, bass, mid, treb, deep, sagLP, pres, chp, cres, cdip, cpk, cprox, clp1, clp2, clp3, c1, l1, c2, l2, emphIn, emphOut, bodyLP, tight;
        float pre = 1, pow = 1, trim = 1, level = 0, g2 = 1, g3 = 1, lead = 0, bias = 0, biasRel = 0, touchMinLn = 0;
    };

    std::vector<Biquad*> allFrontFilters()
    {
        std::vector<Biquad*> v { &gateLP, &sweepDet, &sweepLP, &amberPre, &amberPost, &amberLP, &amberTr, &duoPre, &duoPost, &qDuoTone, &duoFix, &slapLP, &slapHP };
        for (auto& s : amp)
            for (auto* q : { &s.hp, &s.bright, &s.pm, &s.dc, &s.scoop, &s.bass, &s.mid, &s.treb, &s.deep, &s.sagLP, &s.pres, &s.chp, &s.cres, &s.cdip, &s.cpk, &s.cprox, &s.clp1, &s.clp2, &s.clp3, &s.c1, &s.l1, &s.c2, &s.l2, &s.emphIn, &s.emphOut, &s.bodyLP, &s.tight })
                v.push_back (q);
        return v;
    }
    std::vector<Biquad*> allBackFilters()
    {
        return { &compDet, &tremLo, &tremHi, &tremLoR, &tremHiR, &springSend, &qSpringTone, &echoLPL, &echoLPR };
    }

    // Parameter smoothing: knob positions glide over about 20 ms and coefficients follow every kSub samples.
    bool smooth (float* cf, float* cb, float alpha, bool& snap) noexcept
    {
        bool moving = false;
        for (int i = 0; i < NF; ++i)
        {
            const float t = tgt.f[i];
            if (snap || std::fabs (t - cf[i]) < 1.0e-5f) { if (std::fabs (cf[i] - t) > 0.0f) { cf[i] = t; moving = true; } }
            else { cf[i] += alpha * (t - cf[i]); moving = true; }
        }
        for (int i = 0; i < NB; ++i)
        {
            const float t = tgt.b[i] ? 1.0f : 0.0f;
            if (snap || std::fabs (t - cb[i]) < 1.0e-4f) { if (std::fabs (cb[i] - t) > 0.0f) { cb[i] = t; moving = true; } }
            else { cb[i] += alpha * (t - cb[i]); moving = true; }
        }
        return moving;
    }

    void updateFront() noexcept
    {
        float ampT[kNumVox], cabT = tgt.cabBypass ? 0.0f : 1.0f;
        for (int a = 0; a < kNumVox; ++a)
            ampT[a] = tgt.amp == Trio ? (a < 3 ? 1.0f : 0.0f) : tgt.amp == Blend ? (a >= 4 ? 1.0f : 0.0f) : (voxOf (tgt.amp) == a ? 1.0f : 0.0f);
        bool moving = smooth (cfF, cbF, alphaF, snapF);
        for (int a = 0; a < kNumVox; ++a)
        {
            if (snapF || std::fabs (ampT[a] - ampSel[a]) < 1.0e-4f) { if (std::fabs (ampSel[a] - ampT[a]) > 0.0f) { ampSel[a] = ampT[a]; moving = true; } }
            else { ampSel[a] += alphaF * (ampT[a] - ampSel[a]); moving = true; }
        }
        const float trioT = tgt.amp == Trio ? 1.0f : 0.0f;
        if (snapF || std::fabs (trioT - trioMix) < 1.0e-4f) { if (std::fabs (trioMix - trioT) > 0.0f) { trioMix = trioT; moving = true; } }
        else { trioMix += alphaF * (trioT - trioMix); moving = true; }
        const float blendT = tgt.amp == Blend ? 1.0f : 0.0f;
        if (snapF || std::fabs (blendT - blendMix) < 1.0e-4f) { if (std::fabs (blendMix - blendT) > 0.0f) { blendMix = blendT; moving = true; } }
        else { blendMix += alphaF * (blendT - blendMix); moving = true; }
        if (snapF || std::fabs (cabT - bCab) < 1.0e-4f) { if (std::fabs (bCab - cabT) > 0.0f) { bCab = cabT; moving = true; } }
        else { bCab += alphaF * (cabT - bCab); moving = true; }

        const bool first = snapF;
        snapF = false;
        if (! moving && ! first) return;

        const float* p = cfF; const float* b = cbF;
        const double sr = srF;

        fInG = fromDb (lerp (-12.0f, 24.0f, p[inGain]));
        tuneShift.setSemitones (semitonesOf (p[inTune]));
        fGateOn = p[inGate] < 0.01f ? 0.0f : 1.0f;
        const float thr = expo (0.0003f, 0.05f, p[inGate]) * 20.0f;
        fGateLo = thr * 0.5f; fGateHi = thr * 1.6f;
        if (first) gateLP.set (Biquad::LP, sr, 30.0, -6.0);

        // OCTA
        {
            const bool wasOff = mOcta <= 0.0f;
            mOcta = b[octaOn];
            if (wasOff && mOcta > 0.0f && ! first) octa.reset();
            fOctaSub = std::pow (p[octaSub], 1.5f) * 1.6f; fOctaUp = std::pow (p[octaUp], 1.5f) * 0.85f; fOctaDry = p[octaDry] * 1.1f;
        }

        // CRY
        {
            const bool wasOff = mCry <= 0.0f;
            mCry = b[cryOn]; bCryAuto = b[cryAuto];
            if (wasOff && mCry > 0.0f && ! first) cry.reset();
            fCryPos = p[cryPos];
            fCryQ = lerp (3.0f, 9.0f, p[cryPeak]);
            fCryRes = lerp (2.6f, 4.2f, p[cryPeak]);
            fCryOut = 1.0f / std::sqrt (fCryRes * 0.55f);
            fCryHz = expo (0.6f, 9.0f, p[crySpeed]);
            cryGlide = 1.0f - std::exp (-1.0f / (0.008f * (float) sr));
        }

        // PHASE
        {
            const bool wasOff = mPhase <= 0.0f;
            mPhase = b[phaseOn];
            if (wasOff && mPhase > 0.0f && ! first) { for (auto& st : phaseAp) st.reset(); phaseLast = 0.0f; }
            fPhaseHz = expo (0.08f, 6.0f, p[phaseSpeed]);
            fPhaseSpan = expo (1.5f, 12.0f, p[phaseDepth]);
            fPhaseFb = p[phaseRegen] * 0.72f;
        }

        // VIBE
        {
            const bool wasOff = mVibe <= 0.0f;
            mVibe = b[vibeOn]; bVibeVib = b[vibeVib];
            if (wasOff && mVibe > 0.0f && ! first) for (auto& st : vibeAp) st.reset();
            fVibeHz = expo (0.6f, 9.0f, p[vibeSpeed]);
            fVibeInt = p[vibeInt];
            fVibeOct = lerp (0.4f, 2.6f, p[vibeInt]);
            vibeRise = 1.0f - std::exp (-1.0f / (0.004f * (float) sr));
            vibeFall = 1.0f - std::exp (-1.0f / (0.025f * (float) sr));
        }

        // LIFT
        mLift = b[liftOn]; bLiftGrit = b[liftGrit];
        fLiftG = fromDb (p[liftLevel] * 20.0f); fLiftOut = lerp (1.0f, 0.85f, b[liftGrit]);

        // SWEEP
        mSweep = b[sweepOn];
        {
            const float dir = b[sweepDown], base = lerp (170.0f, 380.0f, b[sweepHi]), range = 4000.0f, pk = p[sweepPeak];
            fSweepBase = base * std::pow (2.0f, dir * range / 1200.0f);
            fSweepDepth = lerp (range, -range, dir);
            fSweepQ = lerp (5.0f, 20.0f, pk);
            fSweepSens = expo (3.0f, 80.0f, p[sweepSens]);
            sweepDet.set (Biquad::LP, sr, lerp (5.0f, 16.0f, b[sweepFast]), -6.0);
            fSweepOut = lerp (1.5f, 0.7f, pk) * lerp (0.6f, 1.8f, dir);
        }

        // AMBER
        mAmber = b[amberOn];
        {
            const float d = expo (1.5f, 40.0f, p[amberGain]);
            fAmberDrv = d;
            fAmberOut = 0.94f * std::pow (d, -0.6f) * fromDb (lerp (-14.0f, 10.0f, p[amberLevel]));
            amberTr.set (Biquad::HS, sr, 2200.0, 0.0, (p[amberTreble] - 0.5f) * 20.0f);
            if (first) { amberPre.set (Biquad::LS, sr, 320.0, 0.0, -9.0); amberPost.set (Biquad::LS, sr, 320.0, 0.0, 7.0); amberLP.set (Biquad::LP, sr, 6500.0, -3.0); }
        }

        // DUO
        {
            const bool wasOpen = mDuo > 0.0f && bDuoOpen > 0.0f, wasMid = mDuo > 0.0f && bDuoOpen < 1.0f;
            mDuo = b[duoOn]; bDuoOpen = b[duoOpen];
            const float g = p[duoGain], t = p[duoTone], level = fromDb (lerp (-14.0f, 10.0f, p[duoLevel]));
            if (mDuo > 0.0f && bDuoOpen < 1.0f)
            {
                if (! wasMid && ! first) for (auto* q : { &duoPre, &duoPost, &qDuoTone, &duoFix }) q->reset();
                fDuoDrv = expo (3.0f, 110.0f, g);
                fDuoOut = 1.256f * std::pow (fDuoDrv, -0.59f) * level;
                qDuoTone.set (Biquad::LP, sr, expo (900.0f, 5200.0f, t), -3.0);
            }
            if (mDuo > 0.0f && bDuoOpen > 0.0f)
            {
                if (! wasOpen && ! first) openDrive.clear();
                openDrive.set (g, t);
                fOpenOut = fromDb (gainTable (kOpenLevelDb, g)) * level;
            }
            if (first)
            {
                duoPre.set (Biquad::LS, sr, 720.0, 0.0, -14.0); duoPost.set (Biquad::LS, sr, 720.0, 0.0, 9.0);
                duoFix.set (Biquad::LP, sr, 6000.0, -3.0);
            }
        }

        // SLAP
        {
            const bool wasOff = mSlap <= 0.0f;
            mSlap = b[slapOn];
            if (wasOff && mSlap > 0.0f && ! first) { slapDelay.clear(); slapLP.reset(); slapHP.reset(); slapCur = -1.0f; }
            fSlapTime = lerp (0.04f, 0.45f, p[slapTime]); fSlapFb = p[slapFb] * 0.85f; fSlapWet = p[slapBlend] * 1.1f;
            if (first) { slapLP.set (Biquad::LP, sr, 2400.0, -3.0); slapHP.set (Biquad::HP, sr, 140.0, -3.0); }
        }

        // amps
        const float cp = p[cabPos], cd = p[cabDist];
        for (int a = 0; a < kNumVox; ++a)
        {
            AmpState& s = amp[a]; const Voicing& V = kVox[a];
            const float trio = a == Glass ? p[trioGlass] : (a == Head ? p[trioHead] : p[trioEdge]);
            // BLEND plays the Dark Side's four: its STACK (circuit 7), RAZOR, IRON and VELVET
            const float blend = a == 7 ? p[blendStack] : (a == 4 ? p[blendRazor] : (a == 5 ? p[blendIron] : p[blendVelvet]));
            s.level = a < 3 ? ampSel[a] * lerp (1.0f, trio * 0.58f, trioMix) : ampSel[a] * lerp (1.0f, blend * 0.58f, blendMix);
            if (s.level <= 1.0e-6f && ! first) continue;

            float gv = 0, pre = 1, pow = 1, brightDb = 0, bassDb = 0, midDb = 0, trebDb = 0, deepDb = 0, presDb = 0, scoopDb = V.scoopDb, midF = V.midF, hpF = V.hp, comp = 1;
            s.g3 = V.g3;
            if (a == Glass)
            {
                const float v = p[glassVol]; gv = v;
                pre = 0.09f * std::pow (10.0f, 1.42f * v + 0.35f * v * v * v); pow = 2.2f;
                brightDb = b[glassBright] * 4.0f * (1.0f - 0.6f * v);
                bassDb = (p[glassBass] - 0.5f) * 24.0f; trebDb = (p[glassTreble] - 0.5f) * 22.0f;
            }
            else if (a == Head)
            {
                const float v = p[headGain]; gv = v;
                pre = 0.08f * std::pow (10.0f, 1.2f * v + 0.3f * v * v * v) * lerp (1.0f, 2.6f, b[headBoost]); pow = 0.5f * std::pow (10.0f, p[headMaster]);
                brightDb = b[headBright] * 5.0f * (1.0f - 0.5f * v);
                bassDb = (p[headBass] - 0.5f) * 22.0f; midDb = (p[headMid] - 0.5f) * 18.0f; trebDb = (p[headTreble] - 0.5f) * 22.0f;
                deepDb = b[headDeep] * 2.5f;
            }
            else if (a == 3)
            {
                // the gain control sits between the first and the second stage, as on the amps this one is modelled after
                const float v = p[stackGain], ld = b[stackLead], tg = b[stackTight]; gv = v;
                pre = V.pre0; pow = 0.4f * std::pow (10.0f, p[stackMaster]);
                s.g2 = V.g2 * std::pow (10.0f, kStackGainK * v);
                brightDb = kStackBright * (1.0f - 0.8f * v);
                deepDb = kStackDeep;
                bassDb = (p[stackBass] - 0.5f) * 22.0f; midDb = (p[stackMid] - 0.5f) * 18.0f; trebDb = (p[stackTreble] - 0.5f) * 22.0f;
                presDb = (p[stackPres] - 0.5f) * 16.0f;
                hpF = lerp (V.hp, kStackTightHp, tg);
                s.lead = ld;
                comp = stackComp (v, ld) * fromDb (ld * gainTable (kTouchStackLeadDb, v));
            }
            else if (a >= 4)
            {
                // the Dark Side amps: same layout as STACK (gain between the first and second stage), the third stage always in
                const HiGainCtl& c = kHiGain[a - 4];
                const float v = p[c.gain], s1 = b[c.sw1], s2 = b[c.sw2]; gv = v;
                pre = V.pre0; pow = 0.4f * std::pow (10.0f, p[c.master]);
                s.g2 = V.g2 * std::pow (10.0f, c.gainK * v) * fromDb (kClear[a - 4].gainDb);
                s.lead = 1.0f;
                bassDb = (p[c.bass] - 0.5f) * 22.0f; midDb = (p[c.mid] - 0.5f) * 18.0f; trebDb = (p[c.treb] - 0.5f) * 22.0f;
                presDb = (p[c.pres] - 0.5f) * 16.0f + kClear[a - 4].airDb;
                const float compDb = gainTable (c.compDb, v) + c.sw1Db * s1;
                if (a == voxOf (Razor))
                {
                    // TIGHT raises the cut ahead of the gain stages, BRIGHT opens the top as on a bright cap that fades with gain
                    hpF = lerp (V.hp * 0.75f, V.hp, s1);
                    brightDb = 2.0f + s2 * 4.0f * (1.0f - 0.7f * v);
                    deepDb = lerp (3.5f, 2.0f, s1);
                }
                else if (a == voxOf (Iron))
                {
                    // SCOOP is the deep mid cut that defines the heavy sound; FLAT keeps the mids for a thicker rhythm. DEEP adds the low resonance.
                    scoopDb = lerp (-1.5f, V.scoopDb, s1);
                    brightDb = 2.5f * (1.0f - 0.6f * v);
                    deepDb = s2 * 6.0f;
                }
                else if (a == voxOf (HiStack))
                {
                    // as on STACK: TIGHT is the coupling cut ahead of the gain, a bright cap that fades with gain, the deep resonance. BRIGHT adds more top.
                    hpF = lerp (V.hp, kStackTightHp, s1);
                    brightDb = kStackBright * (1.0f - 0.8f * v) + s2 * 3.0f * (1.0f - 0.6f * v);
                    deepDb = kStackDeep;
                }
                else
                {
                    // LONG drives the third stage harder for more sustain; WARM rolls off the top and moves the mid push lower
                    s.g3 = V.g3 * lerp (1.0f, 2.2f, s1);
                    brightDb = 3.0f * (1.0f - 0.8f * v) - s2 * 3.0f;
                    midF = lerp (V.midF, 650.0f, s2);
                    trebDb -= s2 * 2.5f;
                    deepDb = 2.0f;
                }
                comp = fromDb (compDb);
            }
            else
            {
                const float v = p[edgeGain], th = b[edgeThick]; gv = v;
                pre = 0.13f * std::pow (10.0f, 1.45f * v + 0.25f * v * v); pow = 0.4f * std::pow (10.0f, p[edgeMaster]);
                brightDb = b[edgeBright] * 5.0f * (1.0f - 0.6f * v);
                bassDb = (p[edgeBass] - 0.5f) * 22.0f; midDb = (p[edgeMid] - 0.5f) * 18.0f; trebDb = (p[edgeTreble] - 0.5f) * 22.0f;
                scoopDb = lerp (V.scoopDb, -1.0f, th); midF = lerp (V.midF, 620.0f, th); deepDb = th * 2.0f;
                presDb = (p[edgePres] - 0.5f) * 16.0f;
                comp = edgeComp (v);
            }
            s.pre = pre; s.pow = pow;
            s.trim = V.trim * std::pow (pre / V.pre0, -0.5f) * std::pow (pow / V.pow0, -0.6f) * comp * fromDb (gainTable (kTouchLevelDb[a], gv));

            s.hp.set (Biquad::HP, sr, hpF, -3.0);
            s.bright.set (Biquad::HS, sr, V.brightF, 0.0, brightDb);
            s.scoop.set (Biquad::PK, sr, V.scoopF, V.scoopQ, scoopDb);
            s.bass.set (Biquad::LS, sr, V.bassF, 0.0, bassDb);
            s.mid.set (Biquad::PK, sr, midF, 0.7, midDb);
            s.treb.set (Biquad::HS, sr, V.trebF, 0.0, trebDb);
            s.deep.set (Biquad::LS, sr, 85.0, 0.0, deepDb);
            s.pres.set (Biquad::HS, sr, 3200.0, 0.0, presDb);
            if (first)
            {
                s.pm.set (Biquad::PK, sr, V.pmF, 0.7, V.preMid);
                if (V.g2 > 0.0f)
                {
                    s.c1.set (Biquad::HP, sr, V.c1, -6.0); s.l1.set (Biquad::LP, sr, V.l1, -3.0);
                    s.c2.set (Biquad::HP, sr, V.c2, -6.0); s.l2.set (Biquad::LP, sr, V.l2, -3.0);
                }
                if (a >= 4) { s.bodyLP.set (Biquad::LP, sr, kClear[a - 4].bodyF, -6.0); s.tight.set (Biquad::HP, sr, kClear[a - 4].tightF, -6.0); }
                s.dc.set (Biquad::HP, sr, 25.0, -6.0); s.sagLP.set (Biquad::LP, sr, 5.0, -6.0);
                s.emphIn.set (Biquad::LS, sr, kTouch[a].emphF, 0.0, -kTouch[a].emphDb); s.emphOut.set (Biquad::LS, sr, kTouch[a].emphF, 0.0, kTouch[a].emphDb);
                s.chp.set (Biquad::HP, sr, V.cHp, qdb (V.cHpQ)); s.cdip.set (Biquad::PK, sr, V.cDipF, 0.9, V.cDipDb);
            }
            const float lp = V.cLp * lerp (1.25f, 0.72f, cp) * lerp (1.0f, 0.9f, cd);
            s.clp1.set (Biquad::LP, sr, lp, qdb (0.85f)); s.clp2.set (Biquad::LP, sr, lp * 1.2f, qdb (0.6f)); s.clp3.set (Biquad::LP, sr, lp * 1.5f, qdb (0.6f));
            s.cpk.set (Biquad::PK, sr, V.cPkF, 1.3, V.cPkDb + lerp (3.0f, -2.5f, cp));
            s.cres.set (Biquad::PK, sr, V.cResF, 1.1, V.cResDb + lerp (-0.5f, 1.5f, cp));
            s.cprox.set (Biquad::LS, sr, 160.0, 0.0, lerp (3.5f, -2.5f, cd));
        }
        fAmpLevel = fromDb (lerp (-18.0f, 12.0f, p[ampLevel]));
    }

    // again: the block is being run through a second time for the effects behind ROOM, so what was cleared stays as it is now
    void updateBack (bool again) noexcept
    {
        const bool moving = smooth (cfB, cbB, alphaB, snapB);
        const bool first = snapB;
        snapB = false;
        if (moving || first) deriveBack (first, again);
    }

    void deriveBack (bool first, bool again) noexcept
    {
        const float* p = cfB; const float* b = cbB;
        const double sr = srB;

        // SQUEEZE
        mComp = b[compOn];
        {
            const float a = p[compAmt];
            fCompT = expo (0.22f, 0.02f, a) * 4.0f; fCompR = 1.0f / lerp (2.0f, 6.0f, a) - 1.0f;
            fCompOut = fromDb (lerp (0.0f, 6.0f, a) + lerp (-6.0f, 12.0f, p[compLevel]));
            if (first) compDet.set (Biquad::LP, sr, 28.0, -6.0);
        }

        // SWAY
        mTrem = b[tremOn];
        {
            const float h = b[tremHarm], d = p[tremDepth] * lerp (0.9f, 1.0f, h);
            fTremHz = expo (0.6f, 9.0f, p[tremSpeed]); fTremBase = 1.0f - d / 2.0f; fTremDl = d / 2.0f; fTremDh = lerp (d / 2.0f, -d / 2.0f, h);
            if (first) { tremLo.set (Biquad::LP, sr, 850.0, -6.02); tremHi.set (Biquad::HP, sr, 850.0, -6.02); tremLoR.set (Biquad::LP, sr, 850.0, -6.02); tremHiR.set (Biquad::HP, sr, 850.0, -6.02); }
        }

        // SPRING
        {
            const bool wasOff = mSpring <= 0.0f;
            mSpring = b[springOn];
            if (wasOff && mSpring > 0.0f && ! first && ! again) { tank.clear(); springSend.reset(); qSpringTone.reset(); }
            const float k = p[springDecay], dec = lerp (1.0f, 3.4f, k);
            tank.setDecay (dec);
            const float pos = k * (kSpringPts - 1); const int i0 = std::min ((int) pos, kSpringPts - 2);
            const float norm = std::exp (lerp (springGain[(size_t) i0], springGain[(size_t) i0 + 1], pos - (float) i0));
            fSpringWet = std::pow (p[springMix], 1.4f) * 0.53f * norm;
            qSpringTone.set (Biquad::LP, sr, expo (1600.0f, 6000.0f, p[springTone]), -3.0);
            if (first) springSend.set (Biquad::HP, sr, 180.0, -3.0);
        }

        // CHORUS: a 7 ms centre delay swept by up to 5 ms. At full MIX the wet taps replace half of the dry signal.
        mChorus = b[chorusOn];
        fChorusHz = expo (0.1f, 4.0f, p[chorusRate]);
        fChorusBase = 0.007f; fChorusDepth = lerp (0.0005f, 0.005f, p[chorusDepth]);
        fChorusWet = p[chorusMix]; fChorusDry = 0.5f;

        // ECHO
        {
            const bool wasOff = mEcho <= 0.0f;
            mEcho = b[echoOn];
            if (wasOff && mEcho > 0.0f && ! first && ! again) { echoL.clear(); echoR.clear(); echoLPL.reset(); echoLPR.reset(); echoCur = -1.0f; }
            const float f = p[echoFb] * 0.88f, pg = b[echoPing], tf = expo (1200.0f, 12000.0f, p[echoTone]);
            fEchoTime = expo (0.06f, 1.2f, p[echoTime]);
            fEchoInR = 1.0f - pg; fEchoLL = f * (1.0f - pg); fEchoRR = f * (1.0f - pg); fEchoLR = f * pg; fEchoRL = f * pg;
            fEchoWet = p[echoMix] * lerp (0.9f, 1.25f, pg);
            echoLPL.set (Biquad::LP, sr, tf, -3.0); echoLPR.set (Biquad::LP, sr, tf, -3.0);
        }

        // ROOM (applied by the wrapper)
        mRoom = b[roomOn];
        fRoomWet = std::pow (p[roomMix], 1.4f) * lerp (1.2f, 0.88f, b[roomHall]);
        fRoomPre = lerp (0.006f, 0.028f, b[roomHall]);

        fMaster = fromDb (lerp (-24.0f, 12.0f, p[outMaster]));
        if (first) masterCur = fMaster;
    }

    float masterSlew() const noexcept { return echoSlew; }

    //==========================================================================
    double srB = 48000, srF = 48000;
    Params tgt;
    float cfF[NF] {}, cbF[NB] {}, cfB[NF] {}, cbB[NB] {};
    float ampSel[kNumVox] { 1, 0, 0, 0 }, trioMix = 0, blendMix = 0, bCab = 1;
    float alphaF = 1, alphaB = 1, echoSlew = 1, slapSlew = 1, biasAtt = 1, pickAtt = 1, pickRel = 1, pickEnv = 0;
    bool snapF = true, snapB = true;
    int subF = 0, subB = 0, osFactor = 1, sweepTick = 0;
    float inPeak = 0, outPeak = 0;

    // the order in use, and the short dip around a change of it
    unsigned char pedalOrder[NumPedals] { 0, 1, 2, 3, 4, 5, 6, 7, 8 }, effectOrder[NumEffects] { 0, 1, 2, 3, 4, 5 };
    bool pedalSwap = false, effectSwap = false, freshF = true, freshB = true;   // fresh: nothing has sounded yet, so no dip
    float pedalFade = 1, effectFade = 1, fadeStepF = 1, fadeStepB = 1;
    float cfStart[NF] {}, cbStart[NB] {};   // the smoothing as the block began
    int subStart = 0; bool snapStart = true, backRan = false;

    // front
    Biquad gateLP, sweepDet, sweepLP, amberPre, amberPost, amberLP, amberTr, duoPre, duoPost, qDuoTone, duoFix, slapLP, slapHP;
    Delay slapDelay;
    AmpState amp[kNumVox];
    double slapPhase = 0;
    float slapCur = -1;
    PitchShift tuneShift;
    float fInG = 1, fGateOn = 0, fGateLo = 0, fGateHi = 1;
    float mLift = 0, bLiftGrit = 0, fLiftG = 1, fLiftOut = 1;
    float mSweep = 0, fSweepBase = 170, fSweepDepth = 4000, fSweepQ = 12, fSweepSens = 10, fSweepOut = 1;
    float mAmber = 0, fAmberDrv = 1, fAmberOut = 1;
    float mDuo = 0, bDuoOpen = 0, fDuoDrv = 1, fDuoOut = 1, fOpenOut = 1;
    OpenDrive openDrive;
    float mSlap = 0, fSlapTime = .1f, fSlapFb = 0, fSlapWet = 0;
    Octaver octa;
    float mOcta = 0, fOctaSub = 0, fOctaUp = 0, fOctaDry = 1;
    Svf cry;
    double cryPhase = 0, phasePhase = 0, vibePhase = 0;
    float mCry = 0, bCryAuto = 0, fCryPos = .5f, fCryQ = 5, fCryRes = 3, fCryOut = 1, fCryHz = 1, cryGlide = 1, cryPosCur = .5f;
    AllPass1 phaseAp[4], vibeAp[4];
    float mPhase = 0, fPhaseHz = .5f, fPhaseSpan = 4, fPhaseFb = 0, phaseLast = 0;
    float mVibe = 0, bVibeVib = 0, fVibeHz = 2, fVibeInt = .6f, fVibeOct = 1, vibeLamp = .5f, vibeRise = 1, vibeFall = 1;
    float fAmpLevel = 1;

    // back
    Biquad compDet, tremLo, tremHi, tremLoR, tremHiR, springSend, qSpringTone, echoLPL, echoLPR;
    Delay echoL, echoR, chorusDelay;
    SpringTank tank;
    double chorusPhase = 0;
    float mChorus = 0, fChorusHz = 0.5f, fChorusBase = 0.007f, fChorusDepth = 0.002f, fChorusWet = 0, fChorusDry = 0.5f;
    std::vector<float> springGain;
    double tremPhase = 0;
    float echoCur = -1;
    float mComp = 0, fCompT = 1, fCompR = 0, fCompOut = 1;
    float mTrem = 0, fTremHz = 2, fTremBase = 1, fTremDl = 0, fTremDh = 0;
    float mSpring = 0, fSpringWet = 0;
    float mEcho = 0, fEchoTime = .3f, fEchoInR = 1, fEchoLL = 0, fEchoRR = 0, fEchoLR = 0, fEchoRL = 0, fEchoWet = 0;
    float mRoom = 0, fRoomWet = 0, fRoomPre = .006f;
    float fMaster = 1, masterCur = 1;
};

//==============================================================================
// Factory presets: overrides on top of the defaults. INPUT, GATE and OUTPUT are left alone.
struct PresetF { int id; float v; };
struct PresetB { int id; bool v; };
struct Preset { const char* name; int amp; std::vector<PresetF> f; std::vector<PresetB> b; };

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> list = {
        { "Glass Clean", Glass, { { compAmt, .35f }, { springMix, .32f } }, { { compOn, true } } },
        { "Slow Burn Lead", Head, { { headGain, .6f }, { headMaster, .6f }, { headMid, .62f }, { amberGain, .4f }, { duoGain, .35f }, { duoTone, .55f }, { springMix, .3f }, { echoTime, .62f }, { echoFb, .3f }, { echoMix, .22f }, { cabPos, .45f }, { ampLevel, .33f } },
                                  { { headBoost, true }, { amberOn, true }, { duoOn, true }, { echoOn, true } } },
        { "Edge Rhythm", Edge, { { edgeGain, .68f }, { edgeMaster, .55f }, { springMix, .22f } }, { { edgeThick, true } } },
        { "Trio Wide", Trio, { { compAmt, .3f }, { springMix, .18f }, { roomMix, .25f } }, { { compOn, true }, { roomOn, true } } },
        { "Sweep Funk", Glass, { { glassVol, .4f }, { sweepSens, .6f }, { sweepPeak, .55f }, { compAmt, .5f } }, { { sweepOn, true }, { compOn, true }, { springOn, false } } },
        { "Slap Shuffle", Edge, { { edgeGain, .64f }, { liftLevel, .35f }, { slapTime, .2f }, { slapFb, .12f }, { slapBlend, .4f }, { springMix, .25f }, { ampLevel, .466f } }, { { slapOn, true }, { liftOn, true } } },
        { "Drift", Head, { { tremSpeed, .42f }, { tremDepth, .7f }, { echoTime, .62f }, { echoFb, .45f }, { echoMix, .3f }, { roomMix, .3f }, { roomDecay, .6f }, { ampLevel, .7f } },
                         { { tremOn, true }, { echoOn, true }, { echoPing, true }, { roomOn, true }, { roomHall, true }, { springOn, false } } },
        { "Stack Crunch", Stack, { { stackGain, .45f }, { stackMid, .6f }, { stackTreble, .58f }, { stackPres, .55f }, { roomMix, .14f }, { roomDecay, .15f } }, { { springOn, false }, { roomOn, true } } },
        { "Hot Rod Lead", Stack, { { stackGain, .55f }, { stackMid, .68f }, { stackTreble, .5f }, { stackPres, .45f }, { cabPos, .45f }, { echoTime, .5f }, { echoFb, .25f }, { echoMix, .16f }, { roomMix, .16f }, { roomDecay, .3f } },
                                 { { stackLead, true }, { springOn, false }, { echoOn, true }, { roomOn, true } } },
        { "Wall of Rhythm", Stack, { { stackGain, .7f }, { stackBass, .58f }, { stackMid, .48f }, { stackTreble, .56f }, { stackPres, .55f } }, { { stackLead, true }, { stackTight, true }, { springOn, false } } },
        // built around touch: clean when picked softly, breaking up as you dig in
        // bank B was retuned with more drive (Ori: far too little gain): each breaks up at about the strength of Low Gain Lead, at the same loudness as before
        { "Edge of Breakup", Edge, { { edgeGain, .695f }, { edgeMaster, .55f }, { edgeMid, .58f }, { liftLevel, .406f }, { springMix, .2f }, { ampLevel, .439f } }, { { liftOn, true } } },
        { "Glass Breakup", Glass, { { glassVol, .935f }, { glassBass, .42f }, { glassTreble, .5f }, { liftLevel, .451f }, { springMix, .25f }, { ampLevel, .363f } }, { { liftOn, true } } },
        { "Lift Push", Head, { { headGain, .8f }, { headMid, .55f }, { springMix, .2f }, { liftLevel, .7f }, { ampLevel, .237f } }, { { liftOn, true }, { liftGrit, true }, { headBoost, true } } },
        { "Amber Touch", Glass, { { amberGain, .75f }, { glassVol, .75f }, { springMix, .28f }, { ampLevel, .492f } }, { { amberOn, true } } },
        { "Open Drive", Head, { { duoGain, .2f }, { headGain, .732f }, { duoTone, .55f }, { duoLevel, .52f }, { springMix, .2f }, { ampLevel, .515f } }, { { duoOn, true }, { duoOpen, true } } },
        { "Tremolo Clean", Glass, { { glassVol, .45f }, { glassBass, .4f }, { glassTreble, .5f }, { tremSpeed, .45f }, { tremDepth, .8f }, { ampLevel, .6f } }, { { tremOn, true }, { springOn, false } } },
        // Ori's own sounds, made the factory standard
        { "Big and Dirty Lead", Stack, { { stackGain, 0.550f }, { stackMid, 0.680f }, { stackTreble, 0.500f }, { stackPres, 0.450f }, { cabPos, 0.450f }, { echoTime, 0.623f }, { echoFb, 0.453f }, { echoMix, 0.160f }, { roomMix, 0.189f }, { roomDecay, 0.300f } },
            { { liftOn, true }, { liftGrit, true }, { amberOn, true }, { duoOn, true }, { stackLead, true }, { compOn, true }, { springOn, false }, { echoOn, true }, { echoPing, true }, { roomOn, true } } },
        { "Low Gain Lead", Head, { { amberGain, 0.400f }, { duoGain, 0.350f }, { duoTone, 0.550f }, { headGain, 0.600f }, { headMid, 0.620f }, { headMaster, 0.600f }, { ampLevel, 0.330f }, { cabPos, 0.450f }, { echoTime, 0.620f }, { echoMix, 0.220f } },
            { { liftOn, true }, { liftGrit, true }, { amberOn, true }, { duoOn, true }, { headBoost, true }, { compOn, true }, { echoOn, true }, { roomOn, true } } },
        { "Classic Rock Lead", Stack, { { stackGain, 0.597f }, { stackBass, 0.606f }, { stackMid, 0.600f }, { stackTreble, 0.599f }, { stackPres, 0.550f }, { duoGain, 0.000f }, { duoLevel, 0.652f }, { roomMix, 0.265f }, { roomDecay, 0.450f } },
            { { liftOn, true }, { amberOn, true }, { duoOn, true }, { duoOpen, true }, { compOn, true }, { roomOn, true } } },
        { "TRI Clean", Trio, { { glassVol, 0.430f }, { glassBass, 0.412f }, { glassTreble, 0.644f }, { headGain, 0.222f }, { headBass, 0.377f }, { headMid, 0.459f }, { headTreble, 0.631f }, { headMaster, 0.911f }, { edgeGain, 0.276f }, { edgeBass, 0.318f }, { edgeMid, 0.286f }, { edgeTreble, 0.583f }, { edgePres, 0.298f }, { edgeMaster, 0.719f }, { trioGlass, 0.485f }, { trioHead, 0.739f }, { trioEdge, 0.479f }, { springMix, 0.320f }, { roomDecay, 0.182f } },
            { { liftOn, true }, { glassBright, false }, { headBright, true }, { compOn, true }, { roomOn, true } } },
        { "Trio Clean", Trio, { { glassTreble, 0.639f }, { trioGlass, 0.516f }, { trioEdge, 0.551f }, { cabPos, 0.477f }, { cabDist, 0.210f }, { springMix, 0.320f } },
            { { compOn, true }, { tremHarm, false }, { roomOn, true } } },
        { "My Rhythm", Edge, { { edgeGain, 0.496f }, { edgeBass, 0.343f }, { edgeMid, 0.263f }, { edgeMaster, 0.673f }, { cabPos, 0.000f }, { cabDist, 1.000f }, { compAmt, 0.685f }, { compLevel, 0.406f }, { springMix, 0.220f } },
            { { edgeBright, true }, { compOn, true } } },
        { "Dry Crunch", Stack, { { slapTime, 0.075f }, { stackGain, 0.705f }, { stackBass, 0.587f }, { stackMid, 0.530f }, { stackTreble, 0.640f }, { stackPres, 0.985f }, { stackMaster, 0.310f }, { compAmt, 0.609f }, { compLevel, 0.484f }, { tremDepth, 0.841f }, { roomMix, 0.140f }, { roomDecay, 0.150f } },
            { { liftOn, true }, { liftGrit, true }, { amberOn, true }, { duoOn, true }, { stackTight, true }, { compOn, true }, { tremHarm, false }, { springOn, false } } },
        // Dark Side amps
        { "Razor Rhythm", Razor, { { razorGain, .6f }, { razorMid, .55f }, { razorPres, .55f }, { liftLevel, .3f }, { roomMix, .12f }, { roomDecay, .15f } },
                                 { { liftOn, true }, { springOn, false }, { roomOn, true } } },
        { "Iron Wall", Iron, { { ironGain, .65f }, { ironBass, .58f }, { ironTreble, .58f } }, { { springOn, false } } },
        { "Velvet Lead", Velvet, { { velvetGain, .6f }, { velvetMid, .65f }, { echoTime, .58f }, { echoFb, .32f }, { echoMix, .2f }, { roomMix, .2f }, { roomDecay, .45f } },
                                 { { velvetLong, true }, { springOn, false }, { echoOn, true }, { roomOn, true } } },
        { "Razor Chug", Razor, { { razorGain, .75f }, { razorBass, .56f }, { razorMid, .45f }, { razorTreble, .58f }, { razorPres, .55f } }, { { springOn, false } } },
        { "Razor Lead", Razor, { { razorGain, .68f }, { razorMid, .64f }, { razorTreble, .52f }, { echoTime, .55f }, { echoFb, .3f }, { echoMix, .18f }, { roomMix, .18f }, { roomDecay, .35f } },
                               { { razorBright, true }, { springOn, false }, { echoOn, true }, { roomOn, true } } },
        { "Iron Sludge", Iron, { { ironGain, .82f }, { ironBass, .62f }, { ironMid, .4f }, { ironTreble, .5f }, { roomMix, .12f }, { roomDecay, .3f } }, { { springOn, false }, { roomOn, true } } },
        { "Velvet Crunch", Velvet, { { velvetGain, .3f }, { velvetMid, .58f }, { velvetTreble, .55f }, { roomMix, .15f }, { roomDecay, .25f } }, { { springOn, false }, { roomOn, true } } },
        { "Dark Blend", Blend, { { razorGain, .6f }, { ironGain, .6f }, { velvetGain, .55f }, { roomMix, .12f }, { roomDecay, .2f } }, { { springOn, false }, { roomOn, true } } },
        { "Shimmer Lead", Velvet, { { velvetGain, .62f }, { velvetMid, .62f }, { echoTime, .6f }, { echoFb, .35f }, { echoMix, .2f }, { roomMix, .32f }, { roomDecay, .65f } },
                                  { { velvetLong, true }, { springOn, false }, { echoOn, true }, { echoPing, true }, { roomOn, true }, { roomHall, true }, { roomShimmer, true } } },
        // Dark Side bank B
        { "Hot Stack Rhythm", HiStack, { { hstackGain, .6f }, { hstackBass, .55f }, { hstackMid, .52f }, { hstackTreble, .56f }, { hstackPres, .55f }, { roomMix, .1f }, { roomDecay, .15f } },
                                       { { springOn, false }, { roomOn, true } } },
        { "Hot Stack Lead", HiStack, { { hstackGain, .72f }, { hstackMid, .66f }, { hstackTreble, .5f }, { hstackPres, .45f }, { cabPos, .45f }, { echoTime, .55f }, { echoFb, .3f }, { echoMix, .18f }, { roomMix, .18f }, { roomDecay, .35f } },
                                     { { hstackTight, false }, { springOn, false }, { echoOn, true }, { roomOn, true } } },
        { "Razor Tight", Razor, { { razorGain, .55f }, { razorBass, .5f }, { razorMid, .5f }, { razorTreble, .55f }, { roomMix, .1f }, { roomDecay, .12f } },
                                { { razorTight, true }, { springOn, false }, { roomOn, true } } },
        { "Iron Lead", Iron, { { ironGain, .7f }, { ironMid, .6f }, { ironTreble, .55f }, { echoTime, .56f }, { echoFb, .3f }, { echoMix, .18f }, { roomMix, .18f }, { roomDecay, .35f } },
                             { { springOn, false }, { echoOn, true }, { roomOn, true } } },
        { "Iron Doom", Iron, { { ironGain, .9f }, { ironBass, .65f }, { ironMid, .35f }, { ironTreble, .48f }, { roomMix, .15f }, { roomDecay, .4f } },
                             { { ironDeep, true }, { ironScoop, true }, { springOn, false }, { roomOn, true } } },
        { "Velvet Edge", Velvet, { { velvetGain, .18f }, { velvetMid, .55f }, { velvetTreble, .58f }, { roomMix, .16f }, { roomDecay, .25f } }, { { springOn, false }, { roomOn, true } } },
        { "Velvet Warm Lead", Velvet, { { velvetGain, .7f }, { velvetMid, .62f }, { velvetTreble, .48f }, { echoTime, .6f }, { echoFb, .32f }, { echoMix, .18f }, { roomMix, .22f }, { roomDecay, .45f } },
                                      { { velvetWarm, true }, { velvetLong, true }, { springOn, false }, { echoOn, true }, { roomOn, true } } },
        { "Blend Lead", Blend, { { razorGain, .65f }, { ironGain, .55f }, { velvetGain, .65f }, { echoTime, .56f }, { echoFb, .3f }, { echoMix, .16f }, { roomMix, .18f }, { roomDecay, .35f } },
                               { { springOn, false }, { echoOn, true }, { roomOn, true } } },
        { "Blend Wall", Blend, { { hstackGain, .7f }, { razorGain, .72f }, { ironGain, .75f }, { velvetGain, .6f }, { roomMix, .1f }, { roomDecay, .15f } }, { { springOn, false }, { roomOn, true } } },
        // board 2 pedals on the Dark Side amps: a drive into a hot lead amp with a little sub octave, and a slow phaser on a heavy rhythm
        { "Octave Lead", Velvet, { { velvetGain, .55f }, { velvetMid, .62f }, { amberGain, .2f }, { amberLevel, .65f }, { octaSub, .3f }, { octaDry, .85f },
                                   { echoTime, .6f }, { echoFb, .3f }, { echoMix, .2f }, { roomMix, .18f }, { roomDecay, .4f } },
                                 { { amberOn, true }, { octaOn, true }, { springOn, false }, { echoOn, true }, { roomOn, true } } },
        { "Phase Riff", Iron, { { ironGain, .6f }, { phaseSpeed, .22f }, { phaseDepth, .65f }, { phaseRegen, .4f } }, { { phaseOn, true }, { springOn, false } } }
    };
    return list;
}

inline Params applyPreset (const Preset& pr, const Params& current)
{
    Params p;
    p.f[inGain] = current.f[inGain]; p.f[outMaster] = current.f[outMaster]; p.f[inTune] = current.f[inTune];
    p.cabBypass = current.cabBypass;
    p.amp = pr.amp;
    // GATE belongs to the sound: off for the clean amps, a little for EDGE, more for STACK and the most on the Dark Side.
    // A preset that lists in.gate itself overrides this below.
    p.f[inGate] = isDarkSideAmp (pr.amp) ? 0.3f : pr.amp == Stack ? 0.2f : pr.amp == Edge ? 0.1f : 0.0f;
    for (auto& o : pr.f) p.f[o.id] = o.v;
    for (auto& o : pr.b) p.b[o.id] = o.v;
    return p;
}

// Pitch of a short mono snapshot by normalised autocorrelation, the same method as the browser tuner.
// Returns the frequency in Hz, or 0 when the signal is too quiet or has no clear pitch.
inline float detectPitch (const float* buf, int n, double sr)
{
    double energy = 0;
    for (int i = 0; i < n; ++i) energy += (double) buf[i] * buf[i];
    if (std::sqrt (energy / n) < 0.006) return 0.0f;

    const int minLag = (int) (sr / 1300.0), maxLag = std::min ((int) (sr / 62.0), n / 2), W = n - maxLag;
    std::vector<float> r ((size_t) maxLag + 2, 0.0f);
    float best = 0;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double ac = 0, m = 0;
        for (int i = 0; i < W; ++i) { const double a = buf[i], b = buf[i + lag]; ac += a * b; m += a * a + b * b; }
        r[(size_t) lag] = m > 0 ? (float) (2.0 * ac / m) : 0.0f;
        best = std::max (best, r[(size_t) lag]);
    }
    if (best < 0.6f) return 0.0f;

    int lag = minLag;
    while (lag <= maxLag && r[(size_t) lag] > 0.0f) ++lag;
    for (; lag < maxLag; ++lag)
    {
        const double a = r[(size_t) lag - 1], b = r[(size_t) lag], c = r[(size_t) lag + 1];
        if (b > 0.9 * best && b >= a && b >= c)
        {
            const double d = 2.0 * (a - 2.0 * b + c), shift = std::fabs (d) > 1.0e-12 ? (a - c) / d : 0.0;
            return (float) (sr / (lag + (std::isfinite (shift) ? shift : 0.0)));
        }
    }
    return 0.0f;
}

inline void formatValue (Fmt fmt, float v, char* out, size_t n)
{
    auto db = [&] (float a, float b)
    {
        float d = lerp (a, b, v);
        if (std::fabs (d) < 0.05f) d = 0.0f;
        std::snprintf (out, n, "%s%.1f dB", d > 0.0f ? "+" : "", (double) d);
    };
    switch (fmt)
    {
        case FmtInDb:    db (-12.0f, 24.0f); break;
        case FmtOutDb:   db (-24.0f, 12.0f); break;
        case FmtLevelDb: db (-18.0f, 12.0f); break;
        case FmtCompDb:  db (-6.0f, 12.0f); break;
        case FmtLiftDb:  std::snprintf (out, n, "+%.1f dB", (double) (v * 20.0f)); break;
        case FmtSlapMs:  std::snprintf (out, n, "%d ms", (int) std::lround (lerp (40.0f, 450.0f, v))); break;
        case FmtEchoMs:  std::snprintf (out, n, "%d ms", (int) std::lround (expo (60.0f, 1200.0f, v))); break;
        case FmtHz:      std::snprintf (out, n, "%.1f Hz", (double) expo (0.6f, 9.0f, v)); break;
        case FmtChorusHz: std::snprintf (out, n, "%.2f Hz", (double) expo (0.1f, 4.0f, v)); break;
        case FmtSlowHz:  std::snprintf (out, n, "%.2f Hz", (double) expo (0.08f, 6.0f, v)); break;
        case FmtRoomS:   std::snprintf (out, n, "%.1f s", (double) lerp (0.6f, 4.5f, v)); break;
        case FmtSemi:    { const int st = semitonesOf (v); if (st == 0) std::snprintf (out, n, "0"); else std::snprintf (out, n, "%+d", st); } break;
        case FmtGate:    if (v < 0.01f) std::snprintf (out, n, "OFF"); else std::snprintf (out, n, "%.1f", (double) (v * 10.0f)); break;
        case Fmt10:
        default:         std::snprintf (out, n, "%.1f", (double) (v * 10.0f)); break;
    }
}
} // namespace kahol
