#pragma once

#include "synombie/dsp/Adsr.h"
#include "synombie/dsp/Drive.h"
#include "synombie/dsp/Filter.h"
#include "synombie/dsp/Lfo.h"
#include "synombie/dsp/LinearGlide.h"
#include "synombie/dsp/ModRoutes.h"
#include "synombie/dsp/RealTime.h"
#include "synombie/dsp/WavetableOscillator.h"

#include <array>
#include <cstdint>

namespace synombie::dsp
{

/** What every voice plays, as the engine hands it over once per block (R34): plain values and
    borrowed tables, mapped from the patch by `render`. */
struct VoiceSettings
{
    struct Oscillator
    {
        bool enabled = false;
        const Wavetable* table = nullptr; // borrowed: its producer keeps it alive (R21)
        WavetableOscillator::Settings settings {};
    };

    std::array<Oscillator, 2> oscillators {};
    FilterSettings filter {};
    Adsr::Params amp {}; // env1, fixed to amplitude (ENG-03)
    Adsr::Params env2 { 5.0, 400.0, 0.0, 300.0 };
    Adsr::Params env3 { 5.0, 400.0, 0.0, 300.0 };
    std::array<LfoSettings, numLfos> lfos {};
    ModRoutes routes {};
    LfoCurves curves {};             // the drawn shapes
    double bendRangeSemitones = 2.0; // the pitch wheel's reach, up and down (ENG-10)
    double pitchSemitones = 0.0;     // both oscillators' (ENG-22), each held within its knob's ends
    double tuneCents = 0.0;
};

/** The instrument's voices (RDD ENG-01 to ENG-05): maxVoices notes, each two wavetable
    oscillators through the filter and the amp envelope, scaled by velocity as the prototype does
    (0.3 + 0.7 velocity).

    Each voice has its own env2, env3, LFOs (from the start of their cycle at the note; a free one is shared and
    runs on, ENG-18, and one that plays once stays at its end, ENG-21) and velocity, which with the mod
    wheel move its levels, positions, pitch (ENG-22), cutoff, resonance and the LFOs' depths (ENG-23) through the
   routes. The matrix is worked out at the ends of every chunk (at most 32 samples, the prototype's block) and its
    targets move in a line between them, so a square LFO's edge is a short ramp, not a click.

    Real-time safe (AUDIO-THREAD.md): a fixed pool of 2 * maxVoices slots, so a steal fades the
    stolen voice out over 5 ms on its own slot while the new note starts on a spare one (R33).
    Continuous settings glide to their targets over 20 ms, per sample, whatever the block size
    (R13), and a new table, unison count or drawn LFO shape fades in over 5 ms (R15, R25); one that arrives during a
    fade waits for its end. A voice whose output turns non-finite is silenced (R36). Unison start phases come from
    a generator seeded in prepare() and reset() (R37). */
class VoicePool
{
public:
    static constexpr int maxVoices = 8;                      // R30: the NFR-03 count
    static constexpr int maxChunk = FilterControl::maxChunk; // samples between two looks at the mod matrix
    static constexpr double fadeSeconds = 0.005;
    static constexpr double glideSeconds = 0.02;
    static constexpr double maxBendStep = 0.009;                            // semitones per sample, under ENG-10's 0.01
    static constexpr double maxPitchSemitones = 24.0, maxTuneCents = 100.0; // the knobs' ends, up and down

    void prepare (double sampleRate) noexcept;

    /** Silences every voice at once and restarts the phase generator; the next block's settings
        apply without a glide. */
    void reset() noexcept;

    /** Starts a note; a note already sounding attacks again on its own voice, keeping its phases.
        With every voice busy, the oldest releasing note is stolen, else the oldest the pedal
        holds, else the oldest held one.
        Velocity is 0 to 1; 0 is a note-off. */
    void noteOn (int midiNote, float velocity) noexcept;

    /** Releases the note, once the pedal lifts if it is down. Unknown notes are ignored. */
    void noteOff (int midiNote) noexcept;

    /** Releases every note and lifts the pedal. */
    void allNotesOff() noexcept;

    /** The mod wheel, 0 to 1 (CC 1): a mod source, gliding like a knob. */
    void setModWheel (float value) noexcept;

    /** Puts a free LFO at this point of its cycle, in cycles: where the song is, once per block while it
        plays. A real jump, as when the song loops, fades over 5 ms (R14). */
    void placeFreeLfo (std::size_t lfo, double cycles) noexcept;

    /** The pitch wheel, -1 to 1 (ENG-10): bends every voice by up to bendRangeSemitones, gliding
        like a knob but never faster than maxBendStep. */
    void setPitchBend (double value) noexcept;

    /** The sustain pedal (CC 64, ENG-11): while it is down, notes let go keep sounding as if held;
        lifting it releases them. */
    void setSustainPedal (bool down) noexcept;

    /** Notes sounding, held or releasing, at most maxVoices; stolen voices fading out are not
        counted. */
    [[nodiscard]] int getNumActiveVoices() const noexcept;

    /** Adds numSamples of every voice into left and right, gliding towards `targets`. */
    void process (const VoiceSettings& targets, float* left, float* right,
                  int numSamples) noexcept SYNOMBIE_NONBLOCKING;

    /** What the routes add to the shared drive over the last process() of at most maxChunk
        samples: the newest sounding note's sources, so one note plays as the prototype does. When
        another note takes over, the amount fades to its own over 5 ms. */
    [[nodiscard]] const Drive::Modulation& driveModulation() const noexcept { return drive; }

    [[nodiscard]] static double noteToHertz (int midiNote) noexcept;

private:
    static constexpr int poolSize = 2 * maxVoices;
    static constexpr int numOscillators = 2;
    static constexpr double largestDrift = 0.002; // cycles a free LFO is moved without a fade

    using ModOffsets = std::array<double, numModTargets>;

    struct Voice
    {
        int note = -1;
        bool sustained = false; // let go, but the pedal holds it
        bool stolen = false;    // fading out after a steal: no longer counts as a voice
        unsigned age = 0;       // order of noteOn calls, for stealing the oldest
        float velocityGain = 0.0f;
        double velocity = 0.0; // the mod source, 0 to 1
        float fade = 0.0f;     // 1, or falling to 0 once stolen
        Adsr amp, env2, env3;
        std::array<Lfo, numLfos> lfos;
        std::array<double, numLfos> lfoFades {};      // 0 to 1, rising through the fade-in
        std::array<LinearGlide, numLfos> lfoJumps {}; // what is left of the value before a jump
        std::array<WavetableOscillator, numOscillators> oscillators;
        VoiceFilter filter;

        // Where the last chunk's modulation ended, so the next goes on from there.
        ModOffsets offsets {};
        double driveStart = 0.0; // the drive's offset where the last chunk began
        SvfGains gains {};
        bool again = false;     // played again while it sounded: an LFO that plays once starts over
        bool fresh = false;     // a new note: its first offsets are its sources' at the start
        bool ownFilter = false; // `gains` is where its own filter plan ended

        [[nodiscard]] bool isActive() const noexcept { return amp.isActive(); }
        void release() noexcept
        {
            amp.noteOff();
            env2.noteOff();
            env3.noteOff();
        }
    };

    enum GlideIndex
    {
        level,
        position,
        tuneCents,
        detuneCents,
        spread,
        on, // osc*.enabled, 0 or 1: apart from the level, so a route cannot wake a disabled oscillator
        numGlides
    };

    /** What every voice shares for one chunk: each glide at its start and end. */
    struct Chunk
    {
        struct End
        {
            std::array<WavetableOscillator::Settings, numOscillators> oscillators {};
            std::array<double, numOscillators> on {};
            ModRoutes routes {};
            double wheel = 0.0, pitch = 0.0, fineTune = 0.0;
            std::array<Lfo, numLfos> freeLfos {};
            std::array<double, numLfos> lfoPhases {}, lfoDepths {}; // the knobs
        };
        End from {}, to {};
        std::array<WavetableOscillator::Fade, numOscillators> shapes {};
        FilterControl::Plan filter {};
        std::array<double, numLfos> lfoCycles {};
        std::array<bool, numLfos> lfoJumped {}; // placed elsewhere, started another way, or drawn anew
        Adsr::Coefficients amp {}, env2 {}, env3 {};
        bool routed = false; // some amount is not 0
        int numSamples = 0;
    };

    [[nodiscard]] bool counts (const Voice& v) const noexcept { return v.isActive() && ! v.stolen; }
    [[nodiscard]] std::uint32_t nextSeed() noexcept;
    /** Random LFO levels: every note since reset() has its own, from 1; 0 is the free ones'. Apart from
        nextSeed(), which the unison phases use. The prototype plays note 1. */
    [[nodiscard]] static std::uint32_t lfoSeed (std::uint32_t noteNumber, std::size_t lfo) noexcept
    {
        return noteNumber * 16u + static_cast<std::uint32_t> (lfo);
    }
    void aimGlides (const VoiceSettings& targets) noexcept;
    void readGlides (Chunk::End& out, const VoiceSettings& targets) const noexcept;
    void nextChunk (const VoiceSettings& targets, int numSamples) noexcept;
    [[nodiscard]] WavetableOscillator::Fade nextShapes (std::size_t oscillator, const VoiceSettings& targets,
                                                        int numSamples) noexcept;
    [[nodiscard]] const Voice* newestVoice() const noexcept;
    void followDrive (const Voice* newest, int numSamples) noexcept;
    [[nodiscard]] static double lfoValue (const Lfo& lfo, LfoStart start, LfoShape shape, double offset,
                                          const LfoCurve& curve) noexcept
    {
        return start == LfoStart::once ? lfo.valueOnce (shape, offset, curve) : lfo.value (shape, offset, curve);
    }
    /** An LFO's depth knob and what the other sources add to it, 0 to 1 (ENG-23). */
    [[nodiscard]] static double lfoDepth (const Voice& v, const Chunk::End& at, std::size_t lfo) noexcept;
    /** Starts over what plays once in a note played again, and fades every jump of an LFO. */
    void startLfoJumps (Voice& v, const VoiceSettings& targets) const noexcept;
    [[nodiscard]] static ModOffsets offsetsOf (const Voice& v, const VoiceSettings& targets,
                                               const Chunk::End& at) noexcept;
    void renderVoice (Voice& v, const VoiceSettings& targets, float* left, float* right) noexcept;
    /** What the pitch knobs and their routes add to a voice's tuning, in cents (ENG-22). */
    [[nodiscard]] static double pitchCents (const Chunk::End& at, const ModOffsets& offsets) noexcept;
    void renderOscillators (Voice& v, const ModOffsets& from, const ModOffsets& to, float* left, float* right) noexcept;
    void filterVoice (Voice& v, const ModOffsets& from, const ModOffsets& to, float* left, float* right) noexcept;

    std::array<Voice, poolSize> voices {};
    std::array<std::array<LinearGlide, numGlides>, numOscillators> glides {};
    struct ShapeFade
    {
        WavetableOscillator::Shape from {}, to {};
        int remaining = 0; // samples left; 0 when `to` plays alone
    };
    std::array<ShapeFade, numOscillators> shapes {}; // R15, R25
    std::array<LinearGlide, numLfos> lfoOctaves {};  // log2 of the rates
    std::array<LinearGlide, numLfos> lfoPhases {}, lfoDepths {};
    std::array<Lfo, numLfos> freeLfos {};       // where the shared ones are now
    std::array<Lfo, numLfos> freeBefore {};     // and were at the end of the last chunk
    std::array<bool, numLfos> freePlaced {};    // placed further than largestDrift since then
    std::array<LfoStart, numLfos> startedAs {}; // the last chunk's settings
    LfoCurves curves {};                        // the drawn shapes the last chunk played
    std::array<bool, numLfos> redrawn {};       // and which of them the next one changes
    std::array<std::array<LinearGlide, numModTargets>, numModSources> amounts {}; // R26
    LinearGlide wheel {};
    double wheelTarget = 0.0;
    LinearGlide bend {};               // semitones
    LinearGlide pitch {}, fineTune {}; // the knobs: semitones and cents
    double bendTarget = 0.0;
    bool pedalDown = false;
    Chunk current {};                 // reused, so nothing large goes on the stack
    FilterControl::Plan voicePlan {}; // a modulated voice's own
    Drive::Modulation drive {};
    LinearGlide driveBlend {};   // what is left of the previous note's drive
    unsigned driveNote = 0;      // the age of the note the drive follows
    bool driveFollowing = false; // some note sounded in the last chunk
    FilterControl filterControl;
    bool glidesSet = false; // false until the first block after prepare() or reset()
    double sampleRate = 48000.0;
    float fadeStep = 1.0f;
    int glideSamples = 960;
    unsigned nextAge = 0;
    std::uint32_t seedState = 0;
};

} // namespace synombie::dsp
