#pragma once

#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_test_macros.hpp>

namespace synombie::test
{

/** Writes what the editor looks like at 100 and 150% to the folder in SYNOMBIE_LOOK_DIR. */
inline void writePictures (ui::SynthEditor& editor, const juce::String& name)
{
    const auto folder = juce::SystemStats::getEnvironmentVariable ("SYNOMBIE_LOOK_DIR", {});
    if (folder.isEmpty())
        SKIP ("SYNOMBIE_LOOK_DIR is not set");
    REQUIRE (juce::File (folder).createDirectory());
    const auto& content = editor.getContent();
    editor.setSize (content.getWidth(), content.getHeight());
    for (const auto scale : { 1.0f, 1.5f })
    {
        auto stream = juce::File (folder)
                          .getChildFile (name + (scale > 1.0f ? "-150.png" : "-100.png"))
                          .createOutputStream();
        REQUIRE (stream != nullptr);
        REQUIRE (stream->setPosition (0));
        REQUIRE (stream->truncate().wasOk());
        CHECK (juce::PNGImageFormat().writeImageToStream (
            editor.createComponentSnapshot (editor.getLocalBounds(), true, scale), *stream));
    }
}

} // namespace synombie::test
