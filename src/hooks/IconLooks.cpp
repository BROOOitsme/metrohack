#include "IconLooks.hpp"

#include "App.hpp"
#include "RandomLook.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GhostTrailEffect.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;
using namespace metro;
using looks::Mode;

namespace {

/// Gives the garage another choice for as long as the game needs to read it.
class Lend {
public:
    Lend(geode::SeedValueRSV& value, int other) : m_value(value), m_own(value.value()) {
        if (other > 0) m_value = other;
    }
    ~Lend() { m_value = m_own; }
    Lend(Lend const&) = delete;
    Lend& operator=(Lend const&) = delete;

private:
    geode::SeedValueRSV& m_value;
    int m_own;
};

Mode modeOf(PlayerObject* p) {
    if (p->m_isShip) return p->m_isPlatformer ? Mode::Jetpack : Mode::Ship;
    if (p->m_isBall) return Mode::Ball;
    if (p->m_isBird) return Mode::Ufo;
    if (p->m_isDart) return Mode::Wave;
    if (p->m_isRobot) return Mode::Robot;
    if (p->m_isSpider) return Mode::Spider;
    return p->m_isSwing ? Mode::Swing : Mode::Cube;
}

void tint(CCNodeRGBA* node, ccColor3B color) {
    if (node && looks::fromCocos(node->getColor()) != looks::fromCocos(color)) node->setColor(color);
}

void tint(CCParticleSystem* particles, ccColor3B color) {
    if (!particles) return;
    auto with = [color](ccColor4F old) { return ccColor4F{color.r / 255.f, color.g / 255.f, color.b / 255.f, old.a}; };
    particles->setStartColor(with(particles->getStartColor()));
    particles->setEndColor(with(particles->getEndColor()));
}

} // namespace

class $modify(LookedPlayer, PlayerObject) {
    struct Fields {
        std::optional<looks::Shown> worn; ///< what it was last coloured with
        bool changed = false;             ///< something is not the way the game made it
        int robot = 0, spider = 0;        ///< the icons these were built with
        int trail = 0, shipFire = 0;      ///< the same for the trails
    };

    void createRobot(int frame) {
        if (int const player = looks::playerIndex(this); player >= 0 && looks::active()) frame = looks::chosenIcon(player, Mode::Robot);
        m_fields->robot = frame;
        PlayerObject::createRobot(frame);
    }
    void createSpider(int frame) {
        if (int const player = looks::playerIndex(this); player >= 0 && looks::active()) frame = looks::chosenIcon(player, Mode::Spider);
        m_fields->spider = frame;
        PlayerObject::createSpider(frame);
    }

    static int wantedTrail(int player) {
        int const own = looks::active() ? looks::all().of(player).trail : 0;
        return own > 0 ? own : GameManager::get()->getPlayerStreak();
    }
    static int wantedShipFire(int player) {
        int const own = looks::active() ? looks::all().of(player).shipFire : 0;
        return own > 0 ? own : GameManager::get()->getPlayerShipFire();
    }

    void setupStreak() {
        int const player = looks::playerIndex(this);
        if (player < 0) return PlayerObject::setupStreak();
        auto* gm = GameManager::get();
        auto& f = *m_fields.self();
        f.trail = wantedTrail(player), f.shipFire = wantedShipFire(player);
        Lend const trail(gm->m_playerStreak, f.trail), fire(gm->m_playerShipFire, f.shipFire);
        PlayerObject::setupStreak();
    }

    void playDeathEffect() {
        int const player = looks::playerIndex(this);
        Lend const effect(GameManager::get()->m_playerDeathEffect, player >= 0 && looks::active() ? looks::all().of(player).death : 0);
        PlayerObject::playDeathEffect();
    }

    /// Before an attempt starts, because this throws away what is left of the old trails.
    void renewTrails(int player) {
        auto& f = *m_fields.self();
        if (f.trail == 0 || (f.trail == wantedTrail(player) && f.shipFire == wantedShipFire(player))) return;
        for (CCNode* trail : {static_cast<CCNode*>(m_regularTrail), static_cast<CCNode*>(m_shipStreak), static_cast<CCNode*>(m_waveTrail)}) {
            if (trail) trail->removeFromParent();
        }
        m_regularTrail = nullptr, m_shipStreak = nullptr, m_waveTrail = nullptr;
        m_alwaysShowStreak = m_disableStreakTint = false; // the game only ever switches these on
        setupStreak();
        f.worn.reset();
    }

    void rebuild(int player) {
        auto& f = *m_fields.self();
        randomLook::apply(this);
        bool const on = looks::active();
        int const robot = on ? looks::chosenIcon(player, Mode::Robot) : looks::garageIcon(Mode::Robot);
        int const spider = on ? looks::chosenIcon(player, Mode::Spider) : looks::garageIcon(Mode::Spider);
        if (f.robot && f.robot != robot) createRobot(robot);
        if (f.spider && f.spider != spider) createSpider(spider);
        f.worn.reset();
    }

    void wear(int player) {
        auto& f = *m_fields.self();
        bool const on = looks::active();
        if (!on && !f.changed) return;
        static auto& random = feature("cosmetic.random_icons");
        static auto& colors = option("cosmetic.random_icons", "colors");
        if (random.active() && colors.asBool()) return; // that one has the last word

        auto const mode = modeOf(this);
        auto look = looks::shown(player, mode);
        if (!on) { // back to the garage
            auto* gm = GameManager::get();
            look = {gm->colorForIdx(gm->getPlayerColor()), gm->colorForIdx(gm->getPlayerColor2()), gm->colorForIdx(gm->getPlayerGlowColor()),
                    gm->getPlayerGlow(), std::nullopt};
            if (player == 1) std::swap(look.first, look.second);
        }
        if (!f.worn || !(*f.worn == look)) {
            setColor(look.first);
            setSecondColor(look.second);
            m_hasGlow = look.hasGlow;
            if (look.hasGlow) enableCustomGlowColor(look.glow);
            else disableCustomGlowColor();
            updateGlowColor();
            updatePlayerGlow();
            f.worn = look;
        }
        auto const extra = look.extra.value_or(ccWHITE);
        tint(m_iconSpriteWhitener, extra);
        tint(m_vehicleSpriteWhitener, extra);
        for (GJRobotSprite* robot : {m_robotSprite, static_cast<GJRobotSprite*>(m_spiderSprite)}) {
            if (robot) tint(robot->m_extraSprite, extra);
        }
        f.changed = on;
        if (!on) return;

        auto const& all = looks::all().of(player);
        auto paint = [&](looks::Override const& o) { return looks::color(o.paint, GameManager::get()->getPlayerColor()); };
        if (all.waveTrail.on) tint(m_waveTrail, paint(all.waveTrail));
        if (all.trailColor.on) tint(m_regularTrail, paint(all.trailColor));
        if (all.particles.on) {
            auto const c = paint(all.particles);
            for (CCParticleSystem* p : std::initializer_list<CCParticleSystem*>{
                     m_playerGroundParticles, m_trailingParticles, m_shipClickParticles, m_vehicleGroundParticles, m_ufoClickParticles,
                     m_robotBurstParticles, m_swingBurstParticles1, m_swingBurstParticles2, m_landParticles0, m_landParticles1}) {
                tint(p, c);
            }
        }
        if (all.dash.on) {
            auto const c = paint(all.dash);
            tint(m_dashFireSprite, c);
            tint(m_dashParticles, c);
        }
    }
};

class $modify(GhostTrailEffect) {
    struct Fields {
        std::optional<ccColor3B> own; ///< from before it was changed
    };
    void trailSnapshot(float dt) {
        int const player = m_playerObject ? looks::playerIndex(m_playerObject) : -1;
        bool const on = player >= 0 && looks::active() && looks::all().of(player).ghost.on;
        auto& own = m_fields->own;
        if (on) {
            if (!own) own = m_color;
            m_color = looks::color(looks::all().of(player).ghost.paint, GameManager::get()->getPlayerColor());
        } else if (own) {
            m_color = *std::exchange(own, std::nullopt);
        }
        GhostTrailEffect::trailSnapshot(dt);
    }
};

class $modify(GJBaseGameLayer) {
    void update(float dt) {
        GJBaseGameLayer::update(dt);
        if (m_player1) static_cast<LookedPlayer*>(m_player1)->wear(0);
        if (m_player2) static_cast<LookedPlayer*>(m_player2)->wear(1);
    }
};

class $modify(PlayLayer) {
    struct Fields {
        std::optional<ccColor3B> bar; ///< the colour the game gave the progress bar
    };
    void resetLevel() {
        if (m_player1) static_cast<LookedPlayer*>(m_player1)->renewTrails(0);
        if (m_player2) static_cast<LookedPlayer*>(m_player2)->renewTrails(1);
        PlayLayer::resetLevel();
    }
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        static auto& vanilla = option("cosmetic.mode_icons", "vanilla_bar");
        if (!m_progressFill || !m_player1) return;
        auto& own = m_fields->bar;
        if (looks::active() && !vanilla.asBool()) {
            if (!own) own = m_progressFill->getColor();
            tint(m_progressFill, looks::shown(0, modeOf(m_player1)).first);
        } else if (own) {
            m_progressFill->setColor(*std::exchange(own, std::nullopt));
        }
    }
};

class $modify(LooksPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto* icon = CCSprite::create("button-icons.png"_spr);
        if (!icon) return;
        icon->setScale(27 / icon->getContentSize().height); // like the round buttons above it
        auto* button = CCMenuItemSpriteExtra::create(icon, this, menu_selector(LooksPauseLayer::onIcons));
        button->setID("icons-button"_spr);
        // With the Node IDs mod there is a column for buttons like this one.
        NodeIDs::provideFor(static_cast<PauseLayer*>(this));
        if (auto* column = getChildByIDRecursive("left-button-menu")) {
            column->addChild(button);
            column->updateLayout();
            return;
        }
        auto* menu = CCMenu::createWithItem(button);
        menu->setID("icons-menu"_spr);
        menu->setPosition(36, CCDirector::get()->getWinSize().height / 2 - 8);
        addChild(menu, 10);
    }
    void onIcons(CCObject*) { looks::openMenu(); }
};

void metro::looks::refresh() {
    auto* layer = GJBaseGameLayer::get();
    if (!layer) return;
    int index = 0;
    for (auto* player : {layer->m_player1, layer->m_player2}) {
        int const at = index++;
        if (!player) continue;
        static_cast<LookedPlayer*>(player)->rebuild(at);
        static_cast<LookedPlayer*>(player)->wear(at);
    }
}
