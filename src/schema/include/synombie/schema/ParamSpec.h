#pragma once

#include <span>
#include <string_view>

namespace synombie::schema
{

enum class Kind
{
    floating,
    integer,
    boolean,
    choice
};

enum class Scale
{
    linear,
    log
};

/** One parameter of the schema (RDD SCH-03, TDD "Parameter record"). Immutable; any thread.

    Values are doubles for every kind: an int is a whole number, a bool is 0 or 1 and an enum is
    the index of its option. `minimum` and `maximum` follow from the kind for bool (0..1) and
    enum (0..options - 1), so every kind maps to and from 0..1 the same way. */
struct ParamSpec
{
    std::string_view id; // dotted path, unit suffix when it has one (SCH-02); saved state
    Kind kind = Kind::floating;
    double defaultValue = 0.0;
    double minimum = 0.0;
    double maximum = 1.0;
    std::string_view unit {};
    Scale scale = Scale::linear;
    std::span<const std::string_view> options {};
    std::string_view description {};
    bool modulatable = false;
    double nudge = 0.0;        // the furthest a variation moves it, in 0..1 travel (SND-03); 0 = never
    bool rhythmic = false;     // a variation moves it by simple ratios only, so it stays in time
    bool offAtMinimum = false; // the lowest value switches it off, and reads so

    /** The part of the id before the first dot: osc1, filter, master. */
    std::string_view group() const noexcept;

    /** The part of the id after the first dot: cutoff_hz, volume_db. */
    std::string_view name() const noexcept;

    /** Value to 0..1: log scale for log parameters, option index over (options - 1) for enums.
        Values outside the range are clamped first. */
    double toNormalised (double value) const noexcept;

    /** 0..1 to value: clamped, rounded for int, bool and enum. */
    double fromNormalised (double normalised) const noexcept;

    /** A value clamped to the range and rounded for int and enum (halves to even, as Python's
        round()); a bool is 1 from 0.5 up. */
    double snap (double value) const noexcept;
};

} // namespace synombie::schema
