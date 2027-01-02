// The modulation panel against the processor, with no window (docs/ARCHITECTURE.md: ui tests):
// routes added, changed and removed by hand reach the patch (RDD ENG-05), and routes made
// elsewhere (an agent, a preset) show up in the panel.
#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <memory>
#include <string>

using namespace synombie;
using Catch::Matchers::WithinAbs;

namespace
{
template<typename Widget>
Widget& child (const juce::Component& parent, const char* id)
{
    auto* widget = dynamic_cast<Widget*> (parent.findChildWithID (id));
    REQUIRE (widget != nullptr);
    return *widget;
}

void pick (ui::ModulationPanel& panel, const char* source, const char* target)
{
    for (const auto& [id, text] : { std::pair { "modSource", schema::sourceName (source) },
                                    std::pair { "modTarget", schema::fullName (*schema::find (target)) } })
    {
        auto& menu = child<juce::ComboBox> (panel, id);
        menu.setText (juce::String (text), juce::sendNotificationSync);
        REQUIRE (menu.getSelectedId() != 0); // the menu has this name
    }
}

void click (juce::Component& parent, const char* id)
{
    auto& button = child<juce::Button> (parent, id);
    REQUIRE (button.isEnabled());
    REQUIRE (button.onClick != nullptr);
    button.onClick();
}

juce::String status (const ui::ModulationPanel& panel)
{
    return child<juce::Label> (panel, "modStatus").getText();
}
} // namespace

TEST_CASE ("the modulation menus list the schema's sources and targets", "[ui][mod]")
{
    engine::SynthProcessor p;
    ui::ModulationPanel panel (p.getPatchBinding());

    int targets = 0;
    for (const auto& spec : schema::parameters())
        targets += spec.modulatable ? 1 : 0;
    CHECK (child<juce::ComboBox> (panel, "modSource").getNumItems() == static_cast<int> (schema::modSources().size()));
    CHECK (child<juce::ComboBox> (panel, "modTarget").getNumItems() == targets);
    CHECK_FALSE (child<juce::Button> (panel, "modAdd").isEnabled()); // nothing picked yet
}

TEST_CASE ("a route is added, changed and removed by hand", "[ui][mod]")
{
    engine::SynthProcessor p;
    ui::ModulationPanel panel (p.getPatchBinding());
    const auto& routes = p.getPatchBinding().patch().state().mods;

    pick (panel, "lfo1", "filter.cutoff_hz");
    click (panel, "modAdd");
    REQUIRE (routes.size() == 1);
    CHECK (routes[0].source == "lfo1");
    CHECK (routes[0].target == "filter.cutoff_hz");
    CHECK_THAT (routes[0].amount, WithinAbs (ui::ModulationPanel::newRouteAmount, 1e-12));

    auto* row = panel.findRow ("lfo1", "filter.cutoff_hz");
    REQUIRE (row != nullptr);
    auto& amount = child<juce::Slider> (*row, "amount");
    CHECK_THAT (amount.getValue(), WithinAbs (ui::ModulationPanel::newRouteAmount, 1e-12));

    amount.setValue (-0.6, juce::sendNotificationSync);
    CHECK_THAT (routes[0].amount, WithinAbs (-0.6, 1e-12));
    panel.refresh();
    CHECK (panel.findRow ("lfo1", "filter.cutoff_hz") == row); // the same row, mid-drag too

    SECTION ("adding it again keeps its amount and says so")
    {
        click (panel, "modAdd");
        REQUIRE (routes.size() == 1);
        CHECK_THAT (routes[0].amount, WithinAbs (-0.6, 1e-12));
        CHECK (status (panel).contains ("already there"));
    }

    SECTION ("remove")
    {
        click (*row, "remove");
        CHECK (routes.empty());
        panel.refresh();
        CHECK (panel.getNumRows() == 0);
    }

    SECTION ("a slider still held when an agent removes the route does not bring it back")
    {
        p.getPatchBinding().removeModulation ("lfo1", "filter.cutoff_hz");
        amount.setValue (0.5, juce::sendNotificationSync);
        CHECK (routes.empty());
    }
}

TEST_CASE ("routes made elsewhere show up in the panel", "[ui][mod]")
{
    engine::SynthProcessor p;
    auto& binding = p.getPatchBinding();
    REQUIRE (binding.addModulation ("env2", "osc1.wt_pos", 0.4).ok()); // before the editor opens
    ui::ModulationPanel panel (binding);
    REQUIRE (panel.findRow ("env2", "osc1.wt_pos") != nullptr);

    REQUIRE (binding.addModulation ("lfo2", "fx.drive", -0.333).ok()); // while it is open
    REQUIRE (binding.addModulation ("env2", "osc1.wt_pos", 0.8).ok());
    panel.refresh();
    CHECK (panel.getNumRows() == 2);
    CHECK_THAT (child<juce::Slider> (*panel.findRow ("env2", "osc1.wt_pos"), "amount").getValue(),
                WithinAbs (0.8, 1e-12));
    // The slider rounds what it shows; it does not write that back.
    CHECK_THAT (binding.patch().state().mods[1].amount, WithinAbs (-0.333, 1e-12));
}

TEST_CASE ("a full mod matrix refuses another route with a message", "[ui][mod]")
{
    engine::SynthProcessor p;
    auto& binding = p.getPatchBinding();
    std::string freeSource, freeTarget;
    int added = 0;
    for (const auto source : schema::modSources())
        for (const auto& spec : schema::parameters())
        {
            if (! spec.modulatable)
                continue;
            if (added < schema::maxModRoutes)
            {
                REQUIRE (binding.addModulation (source, spec.id, 0.1).ok());
                ++added;
            }
            else
            {
                freeSource = std::string (source);
                freeTarget = std::string (spec.id);
            }
        }
    REQUIRE_FALSE (freeSource.empty());

    ui::ModulationPanel panel (binding);
    pick (panel, freeSource.c_str(), freeTarget.c_str());
    click (panel, "modAdd");
    CHECK (panel.getNumRows() == schema::maxModRoutes);
    CHECK (status (panel).contains ("full"));
}

TEST_CASE ("an LFO to an LFO's depth is refused with the reason (ENG-23)", "[ui][mod]")
{
    engine::SynthProcessor p;
    ui::ModulationPanel panel (p.getPatchBinding());
    pick (panel, "lfo1", "lfo2.depth");
    click (panel, "modAdd");
    CHECK (panel.getNumRows() == 0);
    CHECK (status (panel).contains ("An LFO cannot move an LFO's depth"));
    auto* line = dynamic_cast<juce::Label*> (panel.findChildWithID ("modStatus"));
    REQUIRE (line != nullptr);
    CHECK (line->getTooltip() == line->getText()); // one line cuts a long one
    pick (panel, "modwheel", "lfo2.depth");
    click (panel, "modAdd");
    CHECK (panel.getNumRows() == 1);
}

TEST_CASE ("the editor shows the modulation panel under the knobs", "[ui][mod]")
{
    const auto settings = std::make_shared<storage::UserSettings>();
    REQUIRE (settings->setChatOn (GENERATE (true, false)));
    engine::SynthProcessor p (settings);
    for (const auto* target : { "osc2.level", "osc1.level", "fx.reverb_damping", "osc2.unison_detune" })
        if (schema::find (target)->modulatable)
            REQUIRE (p.getPatchBinding().addModulation ("modwheel", target, 0.2).ok());
    ui::SynthEditor editor (p);
    auto& panel = editor.getModulationPanel();
    const auto knobs = editor.getKnobPage().getBounds();

    CHECK (editor.getContent().getLocalBounds().contains (panel.getBounds()));
    CHECK (panel.getY() >= knobs.getBottom());
    CHECK (panel.getWidth() == knobs.getWidth());
    for (const auto* child : panel.getChildren())
        if (const auto* viewport = dynamic_cast<const juce::Viewport*> (child))
            CHECK (viewport->getHeight() >= 4 * 30); // four routes in sight
}

TEST_CASE ("a route is one line", "[ui][mod]")
{
    const juce::SharedResourcePointer<ui::SharedLook> look;
    engine::SynthProcessor p;
    ui::ModulationPanel panel (p.getPatchBinding());
    panel.setSize (868, 188);
    for (const auto& spec : schema::parameters())
    {
        if (! spec.modulatable)
            continue;
        INFO (std::string (spec.id));
        REQUIRE (p.getPatchBinding().addModulation ("modwheel", spec.id, 0.2).ok());
        panel.refresh();
        auto* row = panel.findRow ("modwheel", juce::String (std::string (spec.id)));
        REQUIRE (row != nullptr);
        const auto& amount = child<juce::Slider> (*row, "amount");
        const auto& remove = child<juce::Button> (*row, "remove");
        const auto& name = child<juce::Label> (*row, "name");
        CHECK (row->getHeight() == 26);
        CHECK (name.getRight() <= amount.getX());
        CHECK (amount.getRight() <= remove.getX());
        CHECK (row->getLocalBounds().contains (remove.getBounds()));
        CHECK (amount.getWidth() > 300);
        CHECK (juce::GlyphArrangement::getStringWidthInt (name.getFont(), name.getText())
               <= name.getBorderSize().subtractedFrom (name.getLocalBounds()).getWidth());
        REQUIRE (p.getPatchBinding().removeModulation ("modwheel", spec.id).ok());
    }
}
