#pragma once

#include "synombie/patch/Diff.h"
#include "synombie/patch/PatchState.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace synombie::patch
{

/** What one edit did. When `error` is set it was refused and the patch is unchanged. */
struct EditResult
{
    std::string error;
    std::vector<Change> changes; // what the edit changed; empty when values were already so
    std::vector<std::string> warnings;

    bool ok() const noexcept { return error.empty(); }
};

/** One requested value: from a tool call, a knob or a preset. */
struct ParamEdit
{
    std::string id;
    nlohmann::json value;
};

/** The current patch and its history; every edit goes through here (PAT-01 to PAT-05), a port
    of the prototype's Patch. Message thread.

    A transaction is one chat turn: begin() before its tool calls, then commit() to accept it as
    one undo step, or reject() to put the patch back exactly as it was (PAT-03, PAT-05). Edits
    made through this class while it is open are part of it; a knob moved mid-turn comes in
    through follow() and stands whatever the turn's fate (PAT-06). */
class Patch
{
public:
    Patch() = default;
    explicit Patch (PatchState initial);

    const PatchState& state() const noexcept { return current; }

    /** Starts again from `initial`, a loaded project: no history, no open transaction. Step numbers go
        on from where they were, so an old one never names a new step. */
    void reset (PatchState initial);

    /** Opens a transaction; does nothing when one is open. */
    void begin (std::string label);

    /** Closes the transaction and returns its diff; a non-empty diff becomes one undo step and
        clears redo. Empty when none was open. */
    std::vector<Change> commit();

    /** Closes the transaction and restores the patch it began with. */
    void reject();

    /** What the open transaction has changed so far; empty when none is open. It stays open. */
    std::vector<Change> pending() const;

    bool inTransaction() const noexcept { return open.has_value(); }

    /** Steps back or forward one transaction; the step's label, or nothing when there is none. */
    std::optional<std::string> undo();
    std::optional<std::string> redo();

    /** The number of the step undo() would take back, nothing when there is none. No two steps
        share one, so whoever made a step can tell whether it is still the newest (MCP-07). */
    std::optional<std::uint64_t> newestStep() const noexcept;

    /** Steps kept; the oldest goes first (TDD "Patch model"). */
    static constexpr std::size_t maxUndoSteps = 100;

    /** Sets values, all or none (PAT-02): one refused value refuses the batch, every reason in
        the error. Out-of-range numbers are clamped with a warning (PAT-01). */
    EditResult setParams (std::span<const ParamEdit> edits);

    /** Adds a route, or changes the amount of the one between the same source and target. The
        amount is clamped to -1..1 with a warning; at most schema::maxModRoutes routes. */
    EditResult addModulation (std::string_view source, std::string_view target, const nlohmann::json& amount);

    EditResult removeModulation (std::string_view source, std::string_view target);

    /** Sets an oscillator's wavetable script and switches its wavetable to custom. */
    EditResult setWavetableScript (std::string_view osc, std::string script);

    /** Draws an LFO's shape (ENG-20) and switches the LFO to it; the list is checkLfoPoints()'s. */
    EditResult setLfoPoints (std::string_view lfo, const nlohmann::json& points);

    /** Puts a whole patch, a loaded preset, in place of this one: inside a transaction it is one
        undo step like any other edit (LIB-08). */
    void replace (PatchState state) { current = std::move (state); }

    /** Names the sound (SND-06). No undo step; inside a transaction reject() takes it back. */
    void setName (std::string name);

    /** Takes a value that moved outside the patch model (a knob, host automation), in
        ParamSpec's representation, snapped to the parameter. It records no undo step. It stands
        whatever happens to the turns around it: an open transaction keeps it on reject and leaves
        it out of its diff, and undo and redo keep it too (PAT-06). Returns whether the value
        changed; an index past the schema changes nothing. */
    bool follow (std::size_t index, double value);

private:
    PatchState current;
    struct Step
    {
        std::string label;
        PatchState state; // the patch on the other side of the step
        std::uint64_t number = 0;
    };
    void addUndoStep (std::string label, PatchState before);

    std::vector<Step> undoSteps, redoSteps;
    std::uint64_t stepsMade = 0;
    std::optional<std::pair<std::string, PatchState>> open;
};

} // namespace synombie::patch
