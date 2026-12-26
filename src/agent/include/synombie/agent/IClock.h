#pragma once

#include <chrono>

namespace synombie::agent
{

/** The time, for a turn's budget and its duration. `engine` implements it; tests move a fake one, so
    a budget test runs instantly. Any thread. */
class IClock
{
public:
    virtual ~IClock() = default;

    /** Time since some fixed moment; never goes back. */
    virtual std::chrono::milliseconds now() const = 0;
};

} // namespace synombie::agent
