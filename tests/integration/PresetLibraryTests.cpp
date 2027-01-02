// Saved presets (LIB-04, LIB-08): the library folder, and save_preset, list_presets and
// load_preset over it. Always in a temporary folder, never the user's library.
#include "fakes/FakeTrash.h"
#include "synombie/engine/McpTools.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/patch/Patch.h"
#include "synombie/storage/PresetLibrary.h"
#include "synombie/storage/SystemTrash.h"
#include "synombie/storage/TasteMemory.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <memory>
#include <string>
#include <vector>

using namespace synombie;
using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;

namespace
{
struct TemporaryFolder
{
    juce::File parent = juce::File::createTempFile ("synombie-library");
    juce::File library = parent.getChildFile ("Library"); // a level down, to see what escapes
    TemporaryFolder() { parent.createDirectory(); }
    ~TemporaryFolder() { parent.deleteRecursively(); }
};

patch::PatchState named (const std::string& name, double drive = 0.3)
{
    patch::Patch p;
    REQUIRE (p.setParams (std::vector<patch::ParamEdit> { { "fx.drive", drive } }).ok());
    REQUIRE (p.addModulation ("lfo1", "filter.cutoff_hz", 0.2).ok());
    auto state = p.state();
    state.meta = { { "name", name }, { "tags", { "bass", "dark" } } };
    return state;
}
} // namespace

TEST_CASE ("a saved preset loads back the same, from a copied folder too (LIB-04)", "[storage]")
{
    const TemporaryFolder temp;
    const storage::PresetLibrary library (temp.library);
    CHECK (library.list().empty());
    CHECK_FALSE (temp.library.exists()); // looking makes nothing
    CHECK_FALSE (library.load ("Dark reese").ok());

    const auto state = named ("Dark reese");
    const auto saved = library.save (state, { { "created", "now" } });
    REQUIRE (saved.error.empty());
    CHECK (saved.folder == temp.library.getChildFile ("Dark reese"));
    CHECK (json::parse (saved.folder.getChildFile ("info.json").loadFileAsString().toStdString())["created"] == "now");
    CHECK (library.load ("Dark reese").state == state);
    CHECK (library.load ("dark REESE").state == state);

    const auto elsewhere = temp.parent.getChildFile ("Elsewhere");
    REQUIRE (temp.library.copyDirectoryTo (elsewhere));
    CHECK (storage::PresetLibrary (elsewhere).load ("Dark reese").state == state);
}

TEST_CASE ("a preset is never replaced", "[storage]")
{
    const TemporaryFolder temp;
    const storage::PresetLibrary library (temp.library);
    REQUIRE (library.save (named ("Pad"), json::object()).error.empty());
    for (const auto* name : { "Pad", "pad" })
    {
        INFO (name);
        CHECK_FALSE (library.save (named (name, 0.9), json::object()).error.empty());
    }
    CHECK (library.list().size() == 1);
    CHECK (library.load ("Pad").state == named ("Pad"));

    // Another name that comes to the same folder is another preset.
    REQUIRE (library.save (named ("Pad?", 0.9), json::object()).error.empty());
    CHECK (library.load ("Pad").state == named ("Pad"));
    CHECK (library.load ("Pad?").state == named ("Pad?", 0.9));
}

TEST_CASE ("any name stays inside the library and keeps its spelling", "[storage]")
{
    const TemporaryFolder temp;
    const storage::PresetLibrary library (temp.library);
    const std::vector<std::string> names { "../../escape", "..",      ".hidden", "a/b\\c: d?",
                                           "CON",          "nul.txt", "???",     "B\xc3\xa4ss \xe9\x9f\xb3" };
    for (const auto& name : names)
    {
        INFO (name);
        const auto saved = library.save (named (name), json::object());
        INFO (saved.error);
        REQUIRE (saved.error.empty());
        CHECK (saved.folder.getParentDirectory() == temp.library);
        CHECK_FALSE (saved.folder.getFileName().startsWith ("."));
        CHECK (library.load (name).state == named (name));
    }
    CHECK (library.list().size() == names.size());
    CHECK (temp.parent.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 1);
}

TEST_CASE ("folders that hold no preset are left out, broken ones refused", "[storage]")
{
    const TemporaryFolder temp;
    const storage::PresetLibrary library (temp.library);
    REQUIRE (library.save (named ("Good"), json::object()).error.empty());
    const auto put = [&] (const char* folder, const char* text)
    {
        temp.library.getChildFile (folder).createDirectory();
        temp.library.getChildFile (folder).getChildFile ("preset.json").replaceWithText (text);
    };
    temp.library.getChildFile ("Empty").createDirectory();
    put ("Not JSON", "{broken");
    put ("Other", R"({"format":"something-else"})");
    put ("Odd meta", R"({"format":"aisynth-preset","meta":{"name":7,"tags":"x"}})");
    put ("Bad value", R"({"format":"aisynth-preset","values":{"filter.type":"notch"}})");

    std::vector<std::string> names;
    for (const auto& e : library.list())
        names.push_back (e.name);
    CHECK (names == std::vector<std::string> { "Bad value", "Good", "Odd meta" });
    CHECK_FALSE (library.load ("Bad value").ok());
}

TEST_CASE ("a deleted preset goes to the trash whole, and only that one (LIB-10)", "[storage][delete]")
{
    const TemporaryFolder temp;
    const auto trash = std::make_shared<test::FakeTrash> (temp.parent.getChildFile ("Bin"));
    const storage::PresetLibrary library (temp.library, trash);
    for (const auto* name : { "Ice", "Pad" })
        REQUIRE (library.save (named (name), { { "created", "now" } }).error.empty());
    const auto copy = temp.library.getChildFile ("Ice copy"); // as one put back from the trash: two share a name
    REQUIRE (temp.library.getChildFile ("Ice").copyDirectoryTo (copy));
    const auto ice = library.list().at (0);
    REQUIRE (ice.folder == temp.library.getChildFile ("Ice"));
    CHECK (library.holds (ice.folder, "now"));
    CHECK_FALSE (library.holds (ice.folder, "then"));

    CHECK (library.remove (ice).empty());
    CHECK (trash->asked == juce::Array<juce::File> { ice.folder });
    for (const auto* file : { "preset.json", "info.json" })
        CHECK (trash->bin.getChildFile ("Ice").getChildFile (file).existsAsFile());
    CHECK_FALSE (library.holds (ice.folder, "now"));
    REQUIRE (library.list().size() == 2);
    CHECK (library.list().at (0).folder == copy);

    CHECK (library.remove (ice) == "'Ice' is no longer in the library.");
    CHECK (trash->asked.size() == 1);
}

TEST_CASE ("what is no preset of this library is never deleted (LIB-10)", "[storage][delete]")
{
    const TemporaryFolder temp;
    const auto trash = std::make_shared<test::FakeTrash> (temp.parent.getChildFile ("Bin"));
    const storage::PresetLibrary library (temp.library, trash);
    REQUIRE (library.save (named ("Ice"), json::object()).error.empty());
    const auto ice = library.list().at (0).folder;
    const auto outside = temp.parent.getChildFile ("Outside");
    const auto deeper = temp.library.getChildFile ("Group").getChildFile ("Ice");
    REQUIRE (ice.copyDirectoryTo (outside));
    REQUIRE (ice.copyDirectoryTo (deeper));
    temp.library.getChildFile ("Notes").createDirectory();

    for (const auto& folder : { outside, temp.library, temp.library.getChildFile ("Notes"), deeper,
                                deeper.getParentDirectory(), juce::File() })
    {
        INFO (folder.getFullPathName());
        CHECK (library.remove ({ "Ice", {}, folder }) == "'Ice' is no longer in the library.");
    }

    // Another sound took its folder after the list was read.
    REQUIRE (ice.deleteRecursively());
    REQUIRE (library.save (named ("Ice?"), json::object()).folder == ice);
    CHECK (library.remove ({ "Ice", {}, ice }) == "'Ice' is no longer in the library.");

#if ! JUCE_WINDOWS
    const auto link = temp.library.getChildFile ("Link");
    REQUIRE (outside.createSymbolicLink (link, false));
    CHECK (library.remove ({ "Ice", {}, link }) == "'Ice' is a link to a folder elsewhere. Delete it by hand.");
#endif
    CHECK (trash->asked.isEmpty());
    CHECK (outside.isDirectory());
}

TEST_CASE ("a trash that refuses deletes nothing (LIB-10)", "[storage][delete]")
{
    using Moved = storage::ITrash::Moved;
    const TemporaryFolder temp;
    const auto trash = std::make_shared<test::FakeTrash> (temp.parent.getChildFile ("Bin"));
    REQUIRE (storage::PresetLibrary (temp.library).save (named ("Ice"), json::object()).error.empty());
    const auto ice = storage::PresetLibrary (temp.library).list().at (0);

    trash->answer = Moved::wouldDelete;
    CHECK (storage::PresetLibrary (temp.library, trash).remove (ice)
           == "There is no Recycle Bin for this drive, so it would be gone for good. Delete its folder by hand: "
               + ice.folder.getFullPathName().toStdString());

    const auto failed = "The system could not move it to the " + std::string (storage::trashName) + ".";
    trash->answer = Moved::failed;
    CHECK (storage::PresetLibrary (temp.library, trash).remove (ice) == failed);
    CHECK (storage::PresetLibrary (temp.library).remove (ice) == failed); // without a trash
    CHECK (storage::PresetLibrary (temp.library).load ("Ice").state == named ("Ice"));
}

TEST_CASE ("a deleted sound is no example of the user's taste any more (LIB-10, SND-05)", "[storage][delete][taste]")
{
    const TemporaryFolder temp;
    const storage::PresetLibrary library (temp.library,
                                          std::make_shared<test::FakeTrash> (temp.parent.getChildFile ("Bin")));
    const auto now = juce::Time::getCurrentTime().toISO8601 (true).toStdString();
    REQUIRE (library.save (named ("Ice"), { { "taste", { { "liked", true }, { "at", now } } } }).error.empty());
    const storage::TasteMemory memory (temp.library, temp.parent.getChildFile ("Logs"));
    REQUIRE (memory.sounds().size() == 1);
    REQUIRE (library.remove (library.list().at (0)).empty());
    CHECK (memory.sounds().empty());
}

TEST_CASE ("the system's own trash takes a folder", "[.trash]") // by hand: it leaves the folder in the user's trash
{
    const auto folder = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                            .getChildFile ("SYNOMBIE test, safe to delete")
                            .getNonexistentSibling();
    REQUIRE (folder.createDirectory().wasOk());
    REQUIRE (folder.getChildFile ("preset.json").replaceWithText ("{}"));
    CHECK (storage::systemTrash()->move (folder) == storage::ITrash::Moved::yes);
    CHECK_FALSE (folder.exists());
}

TEST_CASE ("agents save, list and load presets; a load is one undo step (LIB-08)", "[mcp][engine][storage]")
{
    const TemporaryFolder temp;
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding(), storage::PresetLibrary (temp.library));
    auto& binding = p.getPatchBinding();
    const auto call = [&tools] (const char* name, const json& arguments = json::object())
    {
        const auto result = tools.call (name, arguments.dump());
        INFO (name << ": " << result.text);
        REQUIRE_FALSE (result.isError);
        return json::parse (result.text);
    };
    const auto set = [&call] (const char* id, const json& value)
    { call ("set_params", { { "changes", { { { "id", id }, { "value", value } } } } }); };

    CHECK (call ("list_presets")["presets"].empty());
    set ("filter.cutoff_hz", 420);
    call ("add_modulation", { { "source", "lfo1" }, { "target", "filter.cutoff_hz" }, { "amount", 0.1 } });
    const auto live = binding.patch().state();
    const auto saved = call ("save_preset", { { "name", " Dark reese " }, { "tags", { "bass", "dark" } } });
    CHECK (binding.patch().state() == live); // saving is no edit
    const auto info = juce::File (juce::String::fromUTF8 (saved["path"].get<std::string>().c_str()))
                          .getChildFile ("info.json")
                          .loadFileAsString()
                          .toStdString();
    CHECK (json::parse (info)["measurements"].contains ("centroid_hz"));
    CHECK (call ("list_presets")["presets"]
           == json::array ({ { { "name", "Dark reese" }, { "tags", { "bass", "dark" } } } }));

    set ("filter.cutoff_hz", 5000);
    set ("osc2.enabled", true);
    const auto before = binding.toPresetJson();
    const auto loaded = call ("load_preset", { { "name", "Dark reese" } });
    CHECK (loaded["name"] == "Dark reese");
    CHECK (loaded["non_default_values"] == json { { "filter.cutoff_hz", 420.0 } });
    CHECK (binding.patch().state().values == live.values);
    CHECK (binding.patch().state().mods == live.mods);
    call ("undo");
    CHECK (binding.toPresetJson() == before);

    const auto unknown = tools.call ("load_preset", R"({"name":"Dark rees"})");
    CHECK (unknown.isError);
    CHECK_THAT (unknown.text, ContainsSubstring ("Did you mean 'Dark reese'?"));
    for (const auto* bad :
         { "{}", R"({"name":""})", R"({"name":"  "})", R"({"name":"a\nb"})", R"({"name":7})", "[]",
           R"({"name":"x","tags":"bass"})", R"({"name":"x","tags":[1]})",
           R"({"name":"x","tags":["1","2","3","4","5","6","7","8","9"]})", R"({"name":"Dark reese"})" })
    {
        INFO (bad);
        CHECK (tools.call ("save_preset", bad).isError);
    }
    CHECK (call ("list_presets")["presets"].size() == 1);
    CHECK (binding.toPresetJson() == before);
}
