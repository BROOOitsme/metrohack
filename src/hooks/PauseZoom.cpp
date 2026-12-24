#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CCMouseDispatcher.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;
using namespace metro;

class $modify(CCMouseDispatcher) {
    bool dispatchScrollMSG(float y, float x) {
        static auto& on = feature("level.pause_zoom");
        static auto& closest = option("level.pause_zoom", "max");
        auto* play = PlayLayer::get();
        auto* scene = CCScene::get();
        if (!on.active() || App::get().menuOpen() || !play || !scene || !scene->getChildByType<PauseLayer>(0) || y == 0) {
            return CCMouseDispatcher::dispatchScrollMSG(y, x);
        }
        // Around the mouse, and never past the edges. PlayLayer scales around the middle of the screen.
        CCPoint const middle = CCDirector::get()->getWinSize() / 2, mouse = getMousePos();
        float const before = play->getScale();
        float const after = std::clamp(before * std::pow(1.15f, y < 0 ? 1.f : -1.f), 1.f, closest.asFloat());
        CCPoint const under = (mouse - play->getPosition() - middle) / before;
        CCPoint to = mouse - middle - under * after;
        CCPoint const room = middle * (after - 1);
        to.x = std::clamp(to.x, -room.x, room.x);
        to.y = std::clamp(to.y, -room.y, room.y);
        play->setScale(after);
        play->setPosition(to);
        return true;
    }
};
