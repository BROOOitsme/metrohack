#include "App.hpp"
#include "Backrooms.hpp"
#include "CheatReport.hpp"
#include "Icons.hpp"
#include "Linked.hpp"
#include "Screenshot.hpp"
#include "ui/Ui.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <imgui-cocos.hpp>

using namespace geode::prelude;
using namespace metro;

$on_mod(Loaded) {
    App::get().load();

    auto const resources = Mod::get()->getResourcesDir();
    ImGuiCocos::get()
        .setup([resources] {
            ui::setup((resources / "Inter-Regular.ttf").string(), (resources / "Inter-SemiBold.ttf").string());
        })
        .draw([] {
            applyDisplay();
            applyEditorLength();
            applyCheckpointLimit();
            linked::update();
            cheatReport::update();
            screenshot::capture(false);
            ui::drawStatus();
            ui::drawMenu();
        });

    // Early, so the menu key is seen before imgui-cocos swallows input.
    KeyboardInputEvent()
        .listen(
            [](KeyboardInputData& input) {
                if (backrooms::key(static_cast<int>(input.key), input.action != KeyboardInputData::Action::Release)) {
                    return ListenerResult::Stop;
                }
                if (input.action == KeyboardInputData::Action::Release) return ListenerResult::Propagate;
                bool const repeat = input.action == KeyboardInputData::Action::Repeat;
                return App::get().keyPressed(static_cast<int>(input.key), repeat) ? ListenerResult::Stop
                                                                                 : ListenerResult::Propagate;
            },
            Priority::Early
        )
        .leak();
}

$on_game(ModsLoaded) {
    cheatReport::connect();
    linked::connect();
    icons::putBack();
}

$on_mod(DataSaved) {
    App::get().save();
    icons::remember();
}
