#include "App.hpp"
#include "core/LevelText.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/SongSelectNode.hpp>

using namespace geode::prelude;
using namespace metro;

#ifdef GEODE_IS_WINDOWS
static_assert(GEODE_COMP_GD_VERSION == 22091, "Find the two editor limits again for this version.");
#endif

/// Two numbers that only the editor uses: how far right objects may go, and how far the camera may.
void metro::applyEditorLength() {
    static auto& longer = feature("creator.length");
    constexpr float Limit = 240000, Margin = 30, Times = 128;
    static auto const patches = [] {
        std::vector<Patch*> made;
        auto replace = [&made](uintptr_t offset, float expected, float value) {
            auto* address = reinterpret_cast<float*>(base::get() + offset);
            auto patch = *address == expected ? Mod::get()->patch(address, toBytes(value))
                                              : Result<Patch*>(Err("the game has another number there"));
            if (!patch) return log::error("Editor Extension: {}", patch.unwrapErr());
            (void)patch.unwrap()->disable();
            made.push_back(patch.unwrap());
        };
        replace(0x835c08, Limit, Limit * Times);
        replace(0x835c0c, Limit + Margin, Limit * Times + Margin);
        return made;
    }();
    static bool applied = false;
    if (applied == longer.active()) return;
    applied = longer.active();
    for (auto* patch : patches) (void)(applied ? patch->enable() : patch->disable());
}

class $modify(EditorUI) {
    void constrainGameLayerPosition(float x, float y) {
        static auto& free = feature("creator.free_scroll");
        if (!free.active()) EditorUI::constrainGameLayerPosition(x, y);
    }

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        static auto& hide = feature("creator.hide_ui");
        if (hide.active()) this->showUI(true); // hides it, see below
        return true;
    }

    void onNewCustomItem(CCObject* sender) {
        static auto& unlimited = feature("creator.custom_objects");
        auto* selected = getSelectedObjects();
        if (!unlimited.active() || !selected || selected->count() == 0) return EditorUI::onNewCustomItem(sender);
        // The same steps as the game, without its two limits.
        GameManager::get()->addNewCustomObject(copyObjects(selected, false, false));
        reloadCustomItems();
    }

    void showUI(bool show) {
        static auto& hide = feature("creator.hide_ui");
        if (!hide.active()) return EditorUI::showUI(show);
        // Without this flag the game shows the buttons no matter what it is asked for.
        bool const before = m_uiHidden;
        m_uiHidden = true;
        EditorUI::showUI(false);
        m_uiHidden = before;
    }
};

class $modify(GameObject) {
    std::string getSaveString(GJBaseGameLayer* layer) {
        auto text = GameObject::getSaveString(layer);
        static auto& accurate = feature("creator.accurate_save");
        if (!accurate.active()) return text;
        constexpr float GroundHeight = 90; // saved heights start at the ground
        return withExactPosition(text, getPositionX(), getPositionY() - GroundHeight);
    }
};

class $modify(SongSelectNode) {
    // The song list stops at the last main level, but more songs come with the game.
    static constexpr int LastListed = 21;
    bool extended() {
        static auto& all = feature("creator.default_songs");
        return all.active() && !m_isCustomSong;
    }
    void pick(int id) {
        m_selectedSongID = id;
        m_songChanged = true;
        updateAudioLabel();
    }
    void audioNext(CCObject* sender) {
        if (!extended() || m_selectedSongID < LastListed) return SongSelectNode::audioNext(sender);
        if (LevelTools::getAudioTitle(m_selectedSongID + 1) != "Unknown") pick(m_selectedSongID + 1);
    }
    void audioPrevious(CCObject* sender) {
        if (extended() && m_selectedSongID > LastListed) pick(m_selectedSongID - 1);
        else SongSelectNode::audioPrevious(sender);
    }
};

/// The trails of earlier playtests. The game only keeps the last one.
class OldTrails : public CCDrawNode {
public:
    struct Trail {
        std::vector<CCPoint> first;
        std::vector<std::vector<CCPoint>> second; ///< one for each time there were two players
    };

    static OldTrails* create() {
        auto* node = new OldTrails();
        if (!node->init()) {
            delete node;
            return nullptr;
        }
        node->autorelease();
        node->scheduleUpdate();
        return node;
    }
    void add(Trail trail) {
        if (trail.first.size() < 2) return;
        m_trails.insert(m_trails.begin(), std::move(trail));
        m_drawn = -1;
    }
    void update(float) override {
        static auto& keep = feature("creator.editor_trails");
        static auto& kept = option("creator.editor_trails", "kept");
        constexpr auto HideTrail = "0152"; // the editor's own option
        if (!keep.active()) m_trails.clear();
        if (m_trails.size() > size_t(kept.asInt())) m_trails.resize(size_t(kept.asInt()));
        this->setVisible(!GameManager::get()->getGameVariable(HideTrail));
        if (m_drawn == int(m_trails.size())) return;
        m_drawn = int(m_trails.size());
        this->clear();
        for (size_t i = m_trails.size(); i-- > 0;) { // the newest on top
            float const alpha = 0.6f - 0.45f * float(i) / float(m_trails.size());
            line(m_trails[i].first, {0.2f, 1, 0.2f, alpha});
            for (auto& part : m_trails[i].second) line(part, {0.2f, 1, 1, alpha});
        }
    }

private:
    void line(std::vector<CCPoint> const& points, ccColor4F color) {
        for (size_t i = 1; i < points.size(); ++i) this->drawSegment(points[i - 1], points[i], 0.5f, color);
    }
    std::vector<Trail> m_trails; ///< newest first
    int m_drawn = 0;
};

class $modify(LevelEditorLayer) {
    struct Fields {
        OldTrails* trails = nullptr;
    };

    void onPlaytest() {
        static auto& keep = feature("creator.editor_trails");
        if (keep.active() && m_debugDrawNode && m_debugDrawNode->getParent()) {
            auto& trails = m_fields->trails;
            if (!trails) {
                trails = OldTrails::create();
                trails->setID("old-trails"_spr);
                m_debugDrawNode->getParent()->addChild(trails, m_debugDrawNode->getZOrder());
            }
            OldTrails::Trail last{{m_playerPoints.begin(), m_playerPoints.end()}, {}};
            for (auto& part : m_player2Points) last.second.emplace_back(part.begin(), part.end());
            trails->add(std::move(last)); // the game clears them now
        }
        LevelEditorLayer::onPlaytest();
    }

    void postUpdate(float dt) {
        static auto& smooth = feature("creator.smooth_trail");
        // The game adds a trail point once this timer has counted up far enough.
        if (smooth.active()) m_trailTimer = 1.f;
        LevelEditorLayer::postUpdate(dt);
        static auto& noDeathX = feature("creator.no_death_x");
        if (noDeathX.active() && m_playtestDeathSprite) m_playtestDeathSprite->setVisible(false);
    }

    bool typeExistsAtPosition(int objectID, CCPoint position, bool flipX, bool flipY, float rotation) {
        static auto& over = feature("creator.place_over");
        return !over.active() && LevelEditorLayer::typeExistsAtPosition(objectID, position, flipX, flipY, rotation);
    }
};

class $modify(GameManager) {
    int getIntGameVariable(char const* key) {
        static auto& toolbox = feature("creator.toolbox");
        static auto& columns = option("creator.toolbox", "columns");
        static auto& rows = option("creator.toolbox", "rows");
        if (key && toolbox.active()) {
            std::string_view const name = key;
            if (name == GameVar::EditorButtonsPerRow) return columns.asInt();
            if (name == GameVar::EditorButtonRows) return rows.asInt();
        }
        return GameManager::getIntGameVariable(key);
    }
};
