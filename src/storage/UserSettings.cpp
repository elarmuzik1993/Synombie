#include "synombie/storage/UserSettings.h"

#include <nlohmann/json.hpp>

#include <utility>

namespace synombie::storage
{

namespace
{
using json = nlohmann::json;

constexpr const char* chatKey = "chat";

/** What the file holds; an empty object when there is none or it cannot be read. */
json read (const juce::File& file)
{
    if (! file.existsAsFile())
        return json::object();
    auto content = json::parse (file.loadFileAsString().toStdString(), nullptr, false);
    return content.is_object() ? content : json::object();
}
} // namespace

UserSettings::UserSettings (juce::File settingsFile)
    : file (std::move (settingsFile))
{
    const auto content = read (file);
    if (const auto chat = content.find (chatKey); chat != content.end() && chat->is_boolean())
        chatOn = chat->get<bool>();
}

juce::File UserSettings::defaultFile()
{
    auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    folder = folder.getChildFile ("Application Support"); // JUCE gives ~/Library
#endif
    return folder.getChildFile ("SYNOMBIE").getChildFile ("settings.json");
}

std::shared_ptr<UserSettings> UserSettings::shared()
{
    struct OnDefaultFile : UserSettings
    {
        OnDefaultFile()
            : UserSettings (defaultFile())
        {
        }
    };
    // JUCE counts the holders under a lock, as a host may make instances on several threads, and
    // deletes the object with the last one.
    const auto holder = std::make_shared<juce::SharedResourcePointer<OnDefaultFile>>();
    return { holder, &holder->get() };
}

bool UserSettings::setChatOn (bool on)
{
    chatOn = on;
    if (file == juce::File())
        return true;

    auto content = read (file); // again, to keep what another process or a newer version wrote
    content[chatKey] = on;
    return file.getParentDirectory().createDirectory().wasOk()
        && file.replaceWithText (juce::String (content.dump (1)), false, false, "\n");
}

} // namespace synombie::storage
