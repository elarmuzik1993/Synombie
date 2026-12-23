#pragma once

#include "synombie/agent/IClock.h"

namespace synombie::test
{

/** A clock that moves only when a test moves it. */
class FakeClock final : public agent::IClock
{
public:
    std::chrono::milliseconds now() const override { return time; }

    std::chrono::milliseconds time { 5000 };
};

} // namespace synombie::test
