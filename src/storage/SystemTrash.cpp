#include "synombie/storage/SystemTrash.h"

#if ! JUCE_WINDOWS // SystemTrashWindows.cpp

namespace synombie::storage
{

namespace
{
class JuceTrash final : public ITrash
{
public:
    Moved move (const juce::File& folder) override { return folder.moveToTrash() ? Moved::yes : Moved::failed; }
};
} // namespace

std::shared_ptr<ITrash> systemTrash()
{
    return std::make_shared<JuceTrash>();
}

} // namespace synombie::storage

#endif
