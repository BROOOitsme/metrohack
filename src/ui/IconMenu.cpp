// The icon menu behind the button in the pause menu. Drawn with the game's own sprites.
#include "App.hpp"
#include "IconLooks.hpp"

#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/SliderNode.hpp>

#include <numbers>

using namespace geode::prelude;
using namespace metro;
using namespace metro::looks;

namespace {

constexpr float Width = 542, Height = 294;

CCLabelBMFont* text(std::string const& words, float width, float scale, char const* font = "bigFont.fnt") {
    auto* label = CCLabelBMFont::create(words.c_str(), font);
    label->limitLabelWidth(width, scale, 0.05f);
    return label;
}

/// One of the game's button boxes in any size, with words on it.
CCNode* plate(char const* file, CCSize size, std::string const& words) {
    constexpr float Border = 0.55f; // how big the rounded corners are, compared to the game's
    auto* node = CCNode::create();
    node->setContentSize(size);
    node->setAnchorPoint({0.5f, 0.5f});
    auto* box = NineSlice::create(file);
    box->setContentSize(size / Border);
    box->setScale(Border);
    box->setPosition(size / 2);
    node->addChild(box);
    auto* label = text(words, size.width - 9, size.height / 42);
    label->setPosition(size.width / 2, size.height / 2 + 1);
    node->addChild(label);
    return node;
}

CCNode* panel(CCRect const& at) {
    auto* box = NineSlice::create("square02b_001.png");
    box->setColor({0, 0, 0});
    box->setOpacity(70);
    box->setContentSize(at.size * 2);
    box->setScale(0.5f);
    box->setAnchorPoint({0, 0});
    box->setPosition(at.origin);
    return box;
}

CCSprite* sprite(char const* frame, float height) {
    // Our own pictures are files, the game's are parts of its sheets.
    auto* s = std::string_view(frame).starts_with(""_spr) ? CCSprite::create(frame) : CCSprite::createWithSpriteFrameName(frame);
    if (!s) s = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png"); // a texture pack may lack one
    s->setScale(height / std::max(s->getContentSize().height, 1.f));
    return s;
}

/// Speed and colours of the moving paints.
class PaintPopup : public Popup {
    Paint* m_paint = nullptr;
    std::function<void()> m_done;
    std::vector<CCSprite*> m_swatches;

    bool init(Paint* paint, std::function<void()> done) {
        if (!Popup::init(230, 140, "GJ_square05.png")) return false;
        m_paint = paint, m_done = std::move(done);
        bool const three = paint->kind == Paint::Kind::Fade3, two = paint->kind == Paint::Kind::Fade2;
        setTitle(three ? "Fade 3" : two ? "Fade 2" : paint->kind == Paint::Kind::Pastel ? "Pastel" : "RGB", "bigFont.fnt", 0.5f);
        int const count = three ? 3 : two ? 2 : 0;
        auto* menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_mainLayer->addChild(menu);
        for (int i = 0; i < count; ++i) {
            auto* swatch = sprite("GJ_colorBtn_001.png", 26);
            swatch->setColor(toCocos(paint->colors[i]));
            m_swatches.push_back(swatch);
            auto* button = CCMenuItemExt::createSpriteExtra(swatch, [this, i](auto) {
                auto* pick = ColorPickPopup::create(toCocos(m_paint->colors[i]));
                pick->setCallback([this, i](ccColor4B const& c) {
                    m_paint->colors[i] = {c.r, c.g, c.b};
                    m_swatches[i]->setColor({c.r, c.g, c.b});
                });
                pick->show();
            });
            button->setPosition(115 + (i - (count - 1) / 2.f) * 45, 82);
            menu->addChild(button);
        }
        float const y = count ? 42 : 62;
        auto* label = text("", 200, 0.35f);
        auto show = [label](float seconds) { label->setString(fmt::format("One round: {:.1f} s", seconds).c_str()); };
        label->setPosition(115, y + 15);
        label->setScale(0.35f);
        show(paint->seconds);
        m_mainLayer->addChild(label);
        auto* slider = SliderNode::create([this, show](SliderNode*, float value) {
            m_paint->seconds = value;
            show(value);
        });
        slider->setMin(Paint::MinSeconds);
        slider->setMax(Paint::MaxSeconds);
        slider->setValue(paint->seconds);
        slider->setAnchorPoint({0.5f, 0.5f});
        slider->setPosition(115, y - 6);
        m_mainLayer->addChild(slider);
        return true;
    }
    void onClose(CCObject* sender) override {
        auto const done = m_done;
        Popup::onClose(sender);
        done();
    }

public:
    static PaintPopup* create(Paint* paint, std::function<void()> done) {
        auto* made = new PaintPopup;
        if (made->init(paint, std::move(done))) {
            made->autorelease();
            return made;
        }
        delete made;
        return nullptr;
    }
};

struct Setting {
    std::string label;
    std::function<bool()> on;
    std::function<void()> flip;
};
struct Section {
    std::string title;
    std::vector<Setting> settings;
};

Setting hack(Feature& f, bool opposite = false, std::string label = "") {
    return {label.empty() ? f.name : label, [&f, opposite] { return f.enabled != opposite; },
            [&f] { App::get().setEnabled(f, !f.enabled); }};
}
Setting choice(Option& o) {
    return {o.label, [&o] { return o.asBool(); }, [&o] {
                o.set(!o.asBool());
                App::get().settingsChanged();
            }};
}
Setting miniIcon() {
    return {"Default Mini Icon", [] { return GameManager::get()->getGameVariable(GameVar::DefaultMiniIcon); }, [] {
                bool const on = !GameManager::get()->getGameVariable(GameVar::DefaultMiniIcon);
                GameManager::get()->setGameVariable(GameVar::DefaultMiniIcon, on);
                auto* layer = GJBaseGameLayer::get();
                if (!layer) return;
                for (auto* player : {layer->m_player1, layer->m_player2}) {
                    if (player) player->m_defaultMiniIcon = on;
                }
            }};
}

std::vector<Section> const& sections() {
    static std::vector<Section> const all{
        {"MetroHack", {hack(feature("cosmetic.mode_icons"), true, "Disable"), choice(option("cosmetic.mode_icons", "vanilla_bar"))}},
        {"Randomiser", {hack(feature("cosmetic.random_icons")), choice(option("cosmetic.random_icons", "icons")),
                        choice(option("cosmetic.random_icons", "colors"))}},
        {"General", {hack(feature("bypass.icons")), miniIcon(), hack(feature("cosmetic.frozen_animations")),
                     hack(feature("cosmetic.p1_on_top")), hack(feature("cosmetic.player_on_top"))}},
        {"Effects", {hack(feature("cosmetic.no_robot_fire")), hack(feature("cosmetic.no_swing_fire")), hack(feature("cosmetic.no_dash_fire")),
                     hack(feature("cosmetic.no_spider_dash")), hack(feature("cosmetic.no_portal_circle")),
                     hack(feature("cosmetic.no_death_effect")), hack(feature("cosmetic.no_respawn_flash")),
                     hack(feature("cosmetic.no_particles"))}},
        {"Wave", {hack(feature("cosmetic.solid_wave")), hack(feature("cosmetic.no_wave_pulse")), hack(feature("cosmetic.no_wave_trail")),
                  hack(feature("cosmetic.no_trail_wave")), hack(feature("cosmetic.wave_on_death"))}},
        {"Trail", {hack(feature("cosmetic.no_trail")), hack(feature("cosmetic.no_ghost_trail")), hack(feature("cosmetic.force_ghost"))}},
    };
    return all;
}

class IconMenu : public Popup {
    // Pages 0 to 8 are the gamemodes.
    enum { Main = -1, Trail = Modes, Death, Particles, Ghost };
    static constexpr int Columns = 13, PerPage = Columns * 4;

    int m_page = Main, m_tab = 0, m_iconPage = -1, m_section = 0;
    int m_player = 0; ///< whose icons are shown, and whose are changed while the two are apart
    float m_scroll = 0;
    bool m_rebuild = false;
    ScrollLayer* m_list = nullptr; ///< the settings, while they are shown
    CCNode *m_top = nullptr, *m_body = nullptr;
    CCSprite* m_background = nullptr;
    std::vector<CCSprite*> m_ground;
    struct Moving {
        CCSprite* swatch;
        Paint paint;
    };
    std::vector<Moving> m_moving; ///< swatches that change colour by themselves
    struct Preview {
        SimplePlayer* icon;
        int player;
        Mode mode;
    };
    std::vector<Preview> m_icons;
    struct Tinted {
        CCNodeRGBA* node;
        int player;
        Override PlayerLook::* paint; ///< its colour, or the main one while this is off
    };
    std::vector<Tinted> m_tinted;
    std::vector<std::pair<CCParticleSystem*, int>> m_particles;

    /// From the 2560 x 1440 picture this was planned on.
    static CCPoint at(float x, float y) { return {(x - 60) / 4.5f, (1385 - y) / 4.5f}; }

    bool init() override {
        if (!Popup::init(Width, Height, "GJ_square05.png")) return false;
        m_closeBtn->setVisible(false);
        float const room = CCDirector::get()->getWinSize().width - 18;
        if (room < Width) m_mainLayer->setScale(room / Width);

        auto* stencil = CCLayerColor::create({255, 255, 255, 255}, 533.6f, 84.2f);
        auto* clip = CCClippingNode::create(stencil);
        clip->setPosition(at(79, 467));
        m_mainLayer->addChild(clip);
        m_background = CCSprite::create("game_bg_01_001.png");
        m_background->setAnchorPoint({0, 0});
        m_background->setScale(534 / m_background->getContentSize().width);
        m_background->setPosition({0, -180});
        clip->addChild(m_background);
        for (int i = 0; i < 6; ++i) {
            auto* tile = CCSprite::create("groundSquare_01_001.png");
            tile->setAnchorPoint({0, 1});
            tile->setPosition({i * (tile->getContentSize().width - 1) - 5, 25.5f});
            clip->addChild(tile);
            m_ground.push_back(tile);
        }
        if (auto* line = CCSprite::createWithSpriteFrameName("floorLine_001.png")) {
            line->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
            line->setPosition({267, 25.5f});
            clip->addChild(line);
        }
        m_top = CCNode::create();
        m_top->setContentSize({Width, Height});
        m_body = CCNode::create();
        m_body->setContentSize({Width, Height});
        m_mainLayer->addChild(m_top, 1);
        m_mainLayer->addChild(m_body, 1);
        build();
        scheduleUpdate();
        return true;
    }

    // --- what is being changed --------------------------------------------

    int edited() const { return all().linked ? 0 : m_player; }
    PlayerLook& look() const { return all().players[edited()]; }
    ModeLook& mode() const { return look().modes[m_page]; }

    /// What the colour page is about.
    struct Target {
        Paint* paint = nullptr;
        bool* on = nullptr;   ///< the Override box
        bool glow = false;    ///< the Glow box instead
        int garage = 0;       ///< the colour the garage has for it
    };

    std::vector<std::string> tabs() const {
        if (m_page == Trail) return {"Trail", "Colour"};
        if (m_page == Death) return {"Death Effect"};
        if (m_page == Particles) return {"Base", "Dash Effect"};
        if (m_page == Ghost) return {"Ghost Trail"};
        std::vector<std::string> names{"Icons", "Col 1", "Col 2", "Glow", "Extra"};
        if (Mode(m_page) == Mode::Ship) names.push_back("Ship Fire");
        if (Mode(m_page) == Mode::Wave) names.push_back("Wave Trail");
        return names;
    }

    Target target() const {
        auto* gm = GameManager::get();
        int first = gm->getPlayerColor(), second = gm->getPlayerColor2();
        if (!all().linked && m_player == 1) std::swap(first, second);
        auto over = [&](Override& o, int garage) { return Target{&o.paint, &o.on, false, garage}; };
        constexpr int White = 12;
        if (m_page == Trail && m_tab == 1) return over(look().trailColor, first);
        if (m_page == Particles) return over(m_tab == 0 ? look().particles : look().dash, first);
        if (m_page == Ghost) return over(look().ghost, first);
        if (m_page < 0 || m_page >= Modes) return {};
        if (m_tab == 1) return {&mode().first, nullptr, false, first};
        if (m_tab == 2) return {&mode().second, nullptr, false, second};
        if (m_tab == 3) return {&mode().glowPaint, nullptr, true, gm->getPlayerGlowColor()};
        if (m_tab == 4) return over(mode().extra, White);
        if (m_tab == 5 && Mode(m_page) == Mode::Wave) return over(look().waveTrail, first);
        return {};
    }

    /// After a click. The buttons are made anew, but not while one of them is still being clicked.
    void saved() {
        changed();
        m_rebuild = true;
    }
    void open(int page) {
        if (m_list) m_scroll = m_list->getScrollFromTop();
        m_page = page, m_tab = 0, m_iconPage = -1;
        m_rebuild = true;
    }

    void keyBackClicked() override { back(); }
    void back() {
        if (m_page == Main) return onClose(nullptr);
        open(Main);
    }

    // --- drawing ----------------------------------------------------------

    void update(float dt) override {
        if (std::exchange(m_rebuild, false)) build();
        double const time = now();
        auto const hue = [time](double value) { return toCocos(fromHue(0.3 - time / 48, 1, value)); };
        m_background->setColor(hue(0.55));
        for (auto* tile : m_ground) tile->setColor(hue(1));
        for (auto& m : m_moving) m.swatch->setColor(color(m.paint, 0));
        for (auto& i : m_icons) dress(i.icon, shown(i.player, i.mode));
        auto tint = [](int player, Override PlayerLook::* part) {
            auto const& o = all().of(player).*part;
            return o.on ? color(o.paint, GameManager::get()->getPlayerColor()) : shown(player, Mode::Cube).first;
        };
        for (auto& t : m_tinted) t.node->setColor(tint(t.player, t.paint));
        for (auto& [system, player] : m_particles) {
            auto const c = tint(player, m_tab == 0 ? &PlayerLook::particles : &PlayerLook::dash);
            system->setStartColor({c.r / 255.f, c.g / 255.f, c.b / 255.f, 1});
            system->setEndColor({c.r / 255.f, c.g / 255.f, c.b / 255.f, 0});
        }
    }

    CCMenuItemSpriteExtra* button(CCNode* menu, CCNode* face, CCPoint where, std::function<void()> run) {
        auto* item = CCMenuItemExt::createSpriteExtra(face, [run = std::move(run)](auto) { run(); });
        item->m_scaleMultiplier = 1.1f;
        item->setPosition(where);
        menu->addChild(item);
        return item;
    }
    static CCMenu* menuIn(CCNode* parent) {
        auto* menu = CCMenu::create();
        menu->setPosition({0, 0});
        menu->setContentSize(parent->getContentSize());
        parent->addChild(menu, 2);
        return menu;
    }

    void build() {
        m_moving.clear(), m_icons.clear(), m_tinted.clear(), m_particles.clear();
        m_list = nullptr;
        m_top->removeAllChildren();
        m_body->removeAllChildren();
        auto* corner = menuIn(m_top);
        button(corner, sprite(m_page == Main ? "GJ_closeBtn_001.png" : "GJ_arrow_01_001.png", m_page == Main ? 37 : 33), at(109, 93), [this] { back(); });
        if (m_page == Main) buildMain();
        else buildPage();
        update(0);
        handleTouchPriority(this, true);
    }

    SimplePlayer* icon(Mode which, int player, CCPoint where, bool flipped = false) {
        auto* made = SimplePlayer::create(0);
        made->updatePlayerFrame(chosenIcon(player, which), iconType(which));
        made->setPosition(where);
        if (flipped) made->setScaleX(-1);
        m_top->addChild(made, 1);
        m_icons.push_back({made, player, which});
        return made;
    }

    void buildMain() {
        for (int i = 0; i < Modes; ++i) icon(Mode(i), m_player, at(318 + 240 * i, 285));

        auto* menu = menuIn(m_body);
        std::string const files[] = {"gj_iconBtn_off_001.png", "gj_shipBtn_off_001.png", "gj_jetpackBtn_off_001.png", "gj_ballBtn_off_001.png",
                                     "gj_birdBtn_off_001.png", "gj_dartBtn_off_001.png", "gj_robotBtn_off_001.png", "gj_spiderBtn_off_001.png",
                                     "gj_swingBtn_off_001.png", "gj_streakBtn_off_001.png", "button-death.png"_spr, "button-particles.png"_spr,
                                     "button-ghost.png"_spr};
        int page = 0;
        for (auto const& file : files) {
            button(menu, sprite(file.c_str(), 31), at(165 + 171.6f * page, 580), [this, page] { open(page); });
            ++page;
        }
        auto* number = sprite("button-player.png"_spr, 31);
        auto* digit = CCLabelBMFont::create(m_player == 0 ? "1" : "2", "goldFont.fnt");
        digit->setScale(20 / digit->getContentSize().height / number->getScale() * 1.25f);
        digit->setPosition(number->getContentSize() / 2 + CCSize{-1, 4});
        number->addChild(digit);
        button(menu, number, at(165 + 171.6f * page, 580), [this] {
            m_player = 1 - m_player;
            m_rebuild = true;
        });

        // The list on the left jumps to a section on the right.
        CCRect const left{at(79, 1352), {90, 146.6f}}, right{at(517, 1352), {436.4f, 146.6f}};
        m_body->addChild(panel(left));
        m_body->addChild(panel(right));
        auto* names = ScrollLayer::create(CCRect{{0, 0}, left.size});
        names->ignoreAnchorPointForPosition(true);
        names->setPosition(left.origin);
        auto* list = ScrollLayer::create(CCRect{{0, 0}, right.size});
        list->ignoreAnchorPointForPosition(true);
        list->setPosition(right.origin);
        m_body->addChild(names, 1);
        m_body->addChild(list, 1);

        constexpr float NameRow = 32, TitleRow = 32, Row = 35;
        auto const& groups = sections();
        std::vector<float> starts;
        float height = 0;
        for (auto const& g : groups) {
            starts.push_back(height);
            height += TitleRow + Row * ((g.settings.size() + 2) / 3) - 1.5f;
        }
        height = std::max(height + 6, right.size.height);
        list->m_contentLayer->setContentSize({right.size.width, height});
        auto* settings = menuIn(list->m_contentLayer);
        for (size_t i = 0; i < groups.size(); ++i) {
            float const top = height - starts[i];
            auto* title = text(groups[i].title, 300, 0.8f);
            title->setPosition(right.size.width / 2, top - 16);
            list->m_contentLayer->addChild(title);
            int n = 0;
            for (auto const& s : groups[i].settings) {
                CCPoint const where{74 + 145.3f * (n % 3), top - TitleRow - 15.5f - Row * (n / 3)};
                ++n;
                button(settings, plate(s.on() ? "GJ_button_01.png" : "GJ_button_05.png", {140, 29}, s.label), where, [this, &s] {
                    m_scroll = m_list->getScrollFromTop();
                    s.flip();
                    refresh();
                    m_rebuild = true;
                });
            }
        }
        float const namesHeight = std::max(NameRow * groups.size() + 4, left.size.height);
        names->m_contentLayer->setContentSize({left.size.width, namesHeight});
        auto* jump = menuIn(names->m_contentLayer);
        for (size_t i = 0; i < groups.size(); ++i) {
            bool const here = static_cast<int>(i) == m_section;
            float const start = std::min(starts[i], height - right.size.height);
            button(jump, plate(here ? "GJ_button_02.png" : "GJ_button_01.png", {83, 26}, groups[i].title),
                   {left.size.width / 2, namesHeight - 17 - NameRow * i}, [this, i, start] {
                       m_section = static_cast<int>(i), m_scroll = start;
                       m_rebuild = true;
                   });
        }
        // Stay where it was scrolled to while a button is clicked.
        names->scrollToTop();
        if (NameRow * (m_section + 1) > left.size.height) names->scrollToFromTop(NameRow * (m_section + 1) + 4 - left.size.height);
        list->scrollToFromTop(std::clamp(m_scroll, 0.f, height - right.size.height));
        m_list = list;
    }
    void buildPreview() {
        CCPoint const places[] = {at(799, 285), at(1759, 285)};
        for (int player : {0, 1}) {
            auto const where = places[player];
            float const away = player == 0 ? -1 : 1; // the trails point outwards
            if (m_page < Modes) {
                auto const which = Mode(m_page);
                auto* made = icon(which, player, where, player == 1);
                if (which == Mode::Wave) {
                    made->setRotation(player == 0 ? -45 : 45);
                    zigzag(where, away, player);
                }
            } else if (m_page == Particles) {
                auto* system = CCParticleSystemQuad::create("dragEffect.plist", false);
                if (!system) continue;
                system->setPosition(where);
                system->setPositionType(kCCPositionTypeGrouped);
                m_top->addChild(system);
                m_particles.emplace_back(system, player);
            } else {
                if (m_page == Ghost) {
                    for (int i = 5; i > 0; --i) {
                        auto* copy = CCSprite::createWithSpriteFrameName("playerSquare_001.png");
                        copy->setPosition(where + ccp(away * i * 9, 0));
                        copy->setScale(0.9f - i * 0.05f);
                        copy->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
                        copy->setOpacity(110 - i * 18);
                        m_top->addChild(copy);
                        m_tinted.push_back({copy, player, &PlayerLook::ghost});
                    }
                } else if (m_page == Trail) {
                    int const chosen = all().of(player).trail;
                    auto const file = fmt::format("streak_{:02}_001.png", chosen > 0 ? chosen : GameManager::get()->getPlayerStreak());
                    if (auto* streak = CCSprite::create(file.c_str())) {
                        auto const size = streak->getContentSize();
                        streak->setRotation(90);
                        streak->setScaleX(13 / size.width);
                        streak->setScaleY(110 / size.height);
                        streak->setPosition(where + ccp(away * 55, 0));
                        streak->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
                        m_top->addChild(streak);
                        m_tinted.push_back({streak, player, &PlayerLook::trailColor});
                    }
                }
                icon(Mode::Cube, player, where, player == 1);
            }
        }
        auto* menu = menuIn(m_top);
        button(menu, sprite(all().linked ? "gj_linkBtn_001.png" : "gj_linkBtnOff_001.png", 27), at(1279, 206), [this] { link(); });
        auto* swap = CCNode::create();
        swap->setContentSize({26, 26});
        swap->setAnchorPoint({0.5f, 0.5f});
        auto* face = CCDrawNode::create();
        bool const swapped = all().swapped, usable = all().linked;
        auto disc = [face](float r, ccColor4F c) { face->drawCircle({13, 13}, r, c, 0, c, 40); };
        disc(13, {1, 1, 1, 1}), disc(12, {0, 0, 0, 1});
        disc(10.6f, usable && swapped ? ccColor4F{0.4f, 0.86f, 0.1f, 1} : ccColor4F{0.55f, 0.55f, 0.55f, 1});
        auto square = [face](float x, float y, ccColor4F in, ccColor4F out) {
            face->drawRect(CCRect{x - 4, y - 4, 8, 8}, {0, 0, 0, 1}, 0, {0, 0, 0, 1});
            face->drawRect(CCRect{x - 3, y - 3, 6, 6}, out, 0, out);
            face->drawRect(CCRect{x - 1.4f, y - 1.4f, 2.8f, 2.8f}, in, 0, in);
        };
        ccColor4F const cyan{0.1f, 1, 1, 1}, green{0.45f, 1, 0.1f, 1};
        square(9.5f, 16, cyan, green), square(16.5f, 9.5f, green, cyan);
        swap->addChild(face);
        button(menu, swap, at(1279, 350), [this] {
            if (!all().linked) return Notification::create("Link the players first", NotificationIcon::Info)->show();
            all().swapped = !all().swapped;
            saved();
        });
        if (all().linked) return;
        // Apart, a click on an icon picks whose look the page below changes.
        for (int player : {0, 1}) {
            auto* spot = CCNode::create();
            spot->setContentSize({44, 44});
            spot->setAnchorPoint({0.5f, 0.5f});
            if (player == m_player) {
                auto* frame = sprite("GJ_select_001.png", 44);
                frame->setPosition({22, 22});
                spot->addChild(frame);
            }
            button(menu, spot, places[player], [this, player] {
                m_player = player;
                m_iconPage = -1;
                m_rebuild = true;
            });
        }
    }

    void zigzag(CCPoint from, float away, int player) {
        // Sprites and not a drawing, so that they can change colour.
        constexpr float Step = 17;
        auto* clip = CCClippingNode::create(CCLayerColor::create({255, 255, 255, 255}, 533.6f, 84.2f));
        clip->setPosition(at(79, 467));
        from = from - clip->getPosition();
        m_top->addChild(clip);
        for (int i = 0; i < 11; ++i) {
            auto* piece = CCSprite::createWithSpriteFrameName("whiteSquare60_001.png");
            if (!piece) return;
            auto const size = piece->getContentSize();
            piece->setScaleX((Step * std::numbers::sqrt2_v<float> + 3) / size.width);
            piece->setScaleY(4.2f / size.height);
            bool const up = i % 2 == 0;
            piece->setRotation((up ? 45.f : -45.f) * away);
            piece->setPosition(from + ccp(away * Step * (i + 0.5f), -Step / 2));
            clip->addChild(piece);
            m_tinted.push_back({piece, player, &PlayerLook::waveTrail});
        }
    }

    void link() {
        auto& looks = all();
        looks.linked = !looks.linked;
        // The first time they come apart, Player 2 keeps the look it had.
        static PlayerLook const untouched;
        if (!looks.linked && looks.players[1] == untouched) {
            auto& second = looks.players[1] = looks.players[0];
            auto* gm = GameManager::get();
            for (auto& m : second.modes) {
                if (looks.swapped) {
                    std::swap(m.first, m.second);
                } else { // the garage's colours would change sides
                    if (m.first.kind == Paint::Kind::Own) m.first.kind = Paint::Kind::Palette, m.first.index = gm->getPlayerColor();
                    if (m.second.kind == Paint::Kind::Own) m.second.kind = Paint::Kind::Palette, m.second.index = gm->getPlayerColor2();
                }
            }
        }
        if (looks.linked) m_player = 0;
        saved();
    }

    void buildPage() {
        buildPreview();
        auto const names = tabs();
        auto* menu = menuIn(m_body);
        for (size_t i = 0; i < names.size(); ++i) {
            float const x = 1280 + (i - (names.size() - 1) / 2.f) * 360;
            button(menu, plate(static_cast<int>(i) == m_tab ? "GJ_button_01.png" : "GJ_button_04.png", {68, 22.5f}, names[i]), at(x, 549),
                   [this, i] {
                       m_tab = static_cast<int>(i), m_iconPage = -1;
                       m_rebuild = true;
                   });
        }
        if (target().paint) return buildColors(menu);
        buildIcons(menu);
    }

    void buildIcons(CCMenu* menu) {
        auto* gm = GameManager::get();
        CCRect const box{at(245, 1352), {459.5f, 144.8f}};
        m_body->addChild(panel(box));

        bool const real = m_page < Modes && m_tab == 0; // icons, not effects
        UnlockType const type = m_page == Trail ? UnlockType::Streak : m_page == Death ? UnlockType::Death : UnlockType::ShipFire;
        int const count = real ? gm->countForType(iconType(Mode(m_page))) : m_page == Trail ? 7 : m_page == Death ? 20 : 6;
        int& chosen = real ? mode().icon : m_page == Trail ? look().trail : m_page == Death ? look().death : look().shipFire;
        int const garage = real ? garageIcon(Mode(m_page)) : m_page == Trail ? gm->getPlayerStreak() : m_page == Death ? gm->getPlayerDeathEffect() : gm->getPlayerShipFire();
        int const current = chosen > 0 && chosen <= count ? chosen : garage;
        int const pages = (count + PerPage - 1) / PerPage;
        if (m_iconPage < 0) m_iconPage = std::clamp((current - 1) / PerPage, 0, pages - 1);

        for (int i = 0; i < PerPage; ++i) {
            int const id = m_iconPage * PerPage + i + 1;
            if (id > count) break;
            CCNode* face = nullptr;
            bool open = false;
            if (real) {
                auto* player = SimplePlayer::create(0);
                player->updatePlayerFrame(id, iconType(Mode(m_page)));
                auto look = shown(edited(), Mode(m_page));
                look.hasGlow = false;
                dress(player, look);
                player->setScale(0.88f);
                face = CCNode::create();
                face->setContentSize({32, 32});
                player->setPosition({16, 16});
                face->addChild(player);
                open = gm->isIconUnlocked(id, iconType(Mode(m_page)));
            } else {
                auto const file = m_page == Trail ? fmt::format("player_special_{:02}_001.png", id)
                                  : m_page == Death ? fmt::format("explosionIcon_{:02}_001.png", id) : fmt::format("shipfireIcon_{:02}_001.png", id);
                face = CCNode::create();
                face->setContentSize({32, 32});
                auto* picture = sprite(file.c_str(), 29);
                picture->setPosition({16, 16});
                face->addChild(picture);
                open = id == 1 || gm->isColorUnlocked(id, type);
            }
            face->setAnchorPoint({0.5f, 0.5f});
            if (!open) {
                auto* lock = sprite("GJ_lock_001.png", 15);
                lock->setPosition({16, 16});
                face->addChild(lock, 5);
            }
            CCPoint const where = at(326 + 159.3f * (i % Columns), 778 + 164 * (i / Columns));
            if (id == current) {
                auto* frame = sprite("GJ_select_001.png", 37);
                frame->setPosition(where);
                m_body->addChild(frame, 3);
            }
            button(menu, face, where, [this, id, garage, open, &chosen] {
                if (!open) return Notification::create("Locked. Turn on Unlock Icons to use it", NotificationIcon::Info)->show();
                chosen = id == garage ? 0 : id; // so it follows the garage again
                saved();
            });
        }
        for (int side : {-1, 1}) {
            auto* arrow = sprite("GJ_arrow_02_001.png", 24);
            if (side > 0) arrow->setFlipX(true);
            if (pages < 2) arrow->setOpacity(90);
            button(menu, arrow, at(side < 0 ? 157 : 2400, 1015), [this, side, pages] {
                m_iconPage = (m_iconPage + side + pages) % pages;
                m_rebuild = true;
            });
        }
    }

    void buildColors(CCMenu* menu) {
        auto const t = target();
        m_body->addChild(panel({at(79, 1352), {533.6f, 160.7f}}));
        auto* gm = GameManager::get();
        bool const glowing = t.glow && (mode().glow == Glow::Own ? gm->getPlayerGlow() : mode().glow == Glow::On);
        bool const usable = t.on ? *t.on : true;
        int const faint = usable ? 255 : 90;
        auto pick = [this, usable](CCNode* face, CCMenu* menu, CCPoint where, std::function<void()> run) {
            auto* item = button(menu, face, where, std::move(run));
            item->setEnabled(usable);
        };
        auto mark = [this](CCPoint where) {
            auto* frame = sprite("GJ_select_001.png", 19.5f);
            frame->setPosition(where);
            m_body->addChild(frame, 3);
        };

        auto const kind = t.paint->kind;
        int const selected = kind == Paint::Kind::Own ? t.garage : kind == Paint::Kind::Palette ? t.paint->index : -1;
        auto const type = m_tab == 2 ? UnlockType::Col2 : UnlockType::Col1;
        for (auto const& s : swatches()) {
            float const x = 157 + 359.f * (s.column / 4) + 80 * (s.column % 4);
            float const y = 711 + 82.f * s.row + (s.row >= 3 ? 40 : 0);
            CCPoint const where = s.row == 7 ? at(997 + 80 * s.column, 1290) : at(x, y);
            auto* swatch = sprite("GJ_colorBtn_001.png", 16.2f);
            swatch->setColor(gm->colorForIdx(s.index));
            swatch->setOpacity(faint);
            bool const open = gm->isColorUnlocked(s.index, type);
            if (!open) {
                auto* lock = sprite("GJ_lock_001.png", swatch->getContentSize().height * 0.6f);
                lock->setPosition(swatch->getContentSize() / 2);
                lock->setOpacity(faint);
                swatch->addChild(lock);
            }
            if (s.index == selected) mark(where);
            pick(swatch, menu, where, [this, paint = t.paint, index = s.index, garage = t.garage, open] {
                if (!open) return Notification::create("Locked. Turn on Unlock Icons to use it", NotificationIcon::Info)->show();
                paint->kind = index == garage ? Paint::Kind::Own : Paint::Kind::Palette;
                paint->index = index;
                saved();
            });
        }

        std::pair<char const*, Paint::Kind> const special[] = {{"RGB", Paint::Kind::Rainbow}, {"Pastel", Paint::Kind::Pastel},
                                                               {"Custom", Paint::Kind::Custom}, {"Fade 2", Paint::Kind::Fade2}, {"Fade 3", Paint::Kind::Fade3}};
        int column = 0;
        for (auto const& [name, which] : special) {
            float const x = 1595 + 160.f * column++;
            auto* label = text(name, 31, 0.36f);
            label->setPosition(at(x, 657));
            label->setOpacity(faint);
            m_body->addChild(label);
            auto* swatch = sprite("GJ_colorBtn_001.png", 16.2f);
            auto paint = *t.paint;
            paint.kind = which;
            swatch->setColor(color(paint, 0));
            swatch->setOpacity(faint);
            if (paint.moves()) m_moving.push_back({swatch, paint});
            if (kind == which) mark(at(x, 713));
            pick(swatch, menu, at(x, 713), [this, target = t.paint, which] {
                target->kind = which;
                saved();
            });
            auto* plus = sprite("GJ_plus3Btn_001.png", 13);
            plus->setOpacity(faint);
            pick(plus, menu, at(x, 794), [this, target = t.paint, which] {
                target->kind = which;
                saved();
                if (which != Paint::Kind::Custom) return PaintPopup::create(target, [this] { saved(); })->show();
                auto* picker = ColorPickPopup::create(toCocos(target->colors[0]));
                picker->setCallback([this, target](ccColor4B const& c) {
                    target->colors[0] = {c.r, c.g, c.b};
                    saved();
                });
                picker->show();
            });
        }

        if (!t.on && !t.glow) return;
        bool const ticked = t.glow ? glowing : *t.on;
        button(menu, sprite(ticked ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png", 17), at(157, 1284), [this, t, ticked] {
            if (t.glow) {
                bool const own = GameManager::get()->getPlayerGlow();
                mode().glow = own == !ticked ? Glow::Own : ticked ? Glow::Off : Glow::On;
            } else {
                *t.on = !ticked;
            }
            saved();
        });
        auto* label = text(t.glow ? "Glow" : "Override", 60, 0.38f);
        label->setAnchorPoint({0, 0.5f});
        label->setPosition(at(205, 1284));
        m_body->addChild(label);
    }

public:
    static IconMenu* create() {
        auto* made = new IconMenu;
        if (made->init()) {
            made->autorelease();
            return made;
        }
        delete made;
        return nullptr;
    }
};

} // namespace

void metro::looks::openMenu() {
    if (auto* menu = IconMenu::create()) menu->show();
}
