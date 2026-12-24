#pragma once

#include "synombie/patch/Diff.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <span>

namespace synombie::ui
{

/** What a chat turn changed, one line each, with Accept and Reject (RDD PAT-04, PAT-05). Shows what
    it is given and passes the clicks on. Children carry component ids (changes, accept, reject) for
    tests and accessibility. Message thread. */
class DiffCard : public juce::Component
{
public:
    DiffCard();

    /** Lists these changes. */
    void show (std::span<const patch::Change> changes);

    std::function<void()> onAccept, onReject;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title;
    juce::TextEditor list;
    juce::TextButton accept { "Accept" }, reject { "Reject" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DiffCard)
};

} // namespace synombie::ui
