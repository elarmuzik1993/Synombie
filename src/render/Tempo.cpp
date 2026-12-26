#include "synombie/render/Tempo.h"

namespace synombie::render
{

SyncLength SyncLength::from (std::string_view option) noexcept
{
    const auto isNote = option.starts_with ("1/");
    if (isNote)
        option.remove_prefix (2);

    double number = 0.0;
    while (! option.empty() && option.front() >= '0' && option.front() <= '9')
    {
        number = 10.0 * number + (option.front() - '0');
        option.remove_prefix (1);
    }
    if (! (number > 0.0))
        return {};
    if (! isNote)
        return option == "bar" ? SyncLength { number, true } : SyncLength {};

    const auto quarters = 4.0 / number;
    if (option.empty())
        return { quarters, false };
    if (option == "d")
        return { quarters * 1.5, false };
    if (option == "t")
        return { quarters * 2.0 / 3.0, false };
    return {};
}

} // namespace synombie::render
