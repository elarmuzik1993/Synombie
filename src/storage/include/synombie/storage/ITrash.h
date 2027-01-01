#pragma once

#include <juce_core/juce_core.h>

namespace synombie::storage
{

/** What the system calls its trash, for texts. */
#if JUCE_WINDOWS
inline constexpr const char* trashName = "Recycle Bin";
#else
inline constexpr const char* trashName = "Trash";
#endif

/** Where deleted folders go, so that the user can put them back (LIB-10). Any thread but the audio and message
    threads. */
class ITrash
{
public:
    enum class Moved
    {
        yes,
        wouldDelete, // there is no trash for it, it would be gone for good: nothing was done
        failed
    };

    virtual ~ITrash() = default;

    /** Moves a folder there with all it holds. */
    virtual Moved move (const juce::File& folder) = 0;
};

} // namespace synombie::storage
