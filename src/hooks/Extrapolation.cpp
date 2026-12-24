// The game moves in whole physics steps, so a frame can show the level up to half a step too early
// or too late. Frame Extrapolation draws everything where it would be at the time of the frame.
// Positions are changed right before the level is drawn and put back right after, so nothing that
// counts ever sees them.

#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <array>
#include <cmath>
#include <functional>
#include <utility>

using namespace geode::prelude;
using namespace metro;

namespace {

/// Calls back when the scene draws it. As the first or last child, that is before or after its siblings.
class DrawMark : public CCNode {
public:
    static DrawMark* create(std::function<void()> run) {
        auto* node = new DrawMark();
        node->init();
        node->autorelease();
        node->m_run = std::move(run);
        return node;
    }
    void visit() override { m_run(); }

private:
    std::function<void()> m_run;
};

struct Tracked {
    CCNode* node = nullptr;
    CCPoint position, speed; ///< speed per second
    float rotation = 0, turn = 0;

    // Game objects also move their hitbox when told their position the usual way.
    void place(CCPoint const& to, float angle) const {
        bool const turns = node->getRotationX() == node->getRotationY();
        if (typeinfo_cast<GameObject*>(node)) {
            node->CCNode::setPosition(to);
            if (turns) node->CCNode::setRotation(angle);
        } else {
            node->setPosition(to);
            if (turns) node->setRotation(angle);
        }
    }

    void measure(CCNode* now, double seconds) {
        if (node != now) {
            *this = {.node = now};
            seconds = 0; // nothing to compare with yet
        }
        if (!node) return;
        CCPoint const at = node->getPosition();
        float const angle = node->getRotationX();
        if (seconds > 0) {
            // Teleports, respawns and ground tiles that wrap around are not movement.
            constexpr float TooFast = 4000, TooFastTurn = 4000;
            auto const moved = (at - position) / static_cast<float>(seconds);
            if (std::abs(moved.x) < TooFast && std::abs(moved.y) < TooFast) speed = moved;
            float const turned = std::remainder(angle - rotation, 360.f) / static_cast<float>(seconds);
            if (std::abs(turned) < TooFastTurn) turn = turned;
        }
        position = at;
        rotation = angle;
    }
};

} // namespace

class $modify(ExtrapolatedLayer, PlayLayer) {
    struct Fields {
        std::array<Tracked, 18> nodes;
        bool shifted = false;
    };

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        auto* before = DrawMark::create([this] { shift(); });
        auto* after = DrawMark::create([this] { restore(); });
        before->setID("extrapolation-begin"_spr);
        after->setID("extrapolation-end"_spr);
        addChild(before, -1'000'000);
        addChild(after, 1'000'000);
    }

    /// Looked up for every frame, because triggers can replace the background and the grounds.
    std::array<CCNode*, 18> movingNodes() {
        auto part = [](auto* layer, auto member) { return layer ? static_cast<CCNode*>(layer->*member) : nullptr; };
        return {
            m_objectParent, m_inShaderParent, m_aboveShaderParent,
            m_objectLayer, m_inShaderObjectLayer, m_aboveShaderObjectLayer,
            m_player1, m_player2,
            m_background,
            m_groundLayer, part(m_groundLayer, &GJGroundLayer::m_ground1Sprite), part(m_groundLayer, &GJGroundLayer::m_ground2Sprite),
            m_groundLayer2, part(m_groundLayer2, &GJGroundLayer::m_ground1Sprite), part(m_groundLayer2, &GJGroundLayer::m_ground2Sprite),
            m_middleground, part(m_middleground, &GJMGLayer::m_ground1Sprite), part(m_middleground, &GJMGLayer::m_ground2Sprite),
        };
    }

    void shift() {
        static auto& on = feature("display.extrapolation");
        static auto& stepper = feature("level.frame_stepper");
        auto& session = App::get().session;
        double const simulated = std::exchange(session.simulated, 0);
        auto& f = *m_fields.self();
        auto const nodes = movingNodes();
        for (size_t i = 0; i < nodes.size(); ++i) f.nodes[i].measure(nodes[i], simulated);
        if (!on.active() || stepper.active() || m_hasCompletedLevel) return;
        auto const ahead = static_cast<float>(session.leftover);
        f.shifted = true;
        for (auto const& t : f.nodes) {
            if (t.node) t.place(t.position + t.speed * ahead, t.rotation + t.turn * ahead);
        }
    }

    void restore() {
        auto& f = *m_fields.self();
        if (!std::exchange(f.shifted, false)) return;
        for (auto const& t : f.nodes) {
            if (t.node) t.place(t.position, t.rotation);
        }
    }
};
