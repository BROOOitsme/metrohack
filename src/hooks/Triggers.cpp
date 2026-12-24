#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;
using namespace metro;

class $modify(TriggerLayer, PlayLayer) {
    struct Entry {
        EffectGameObject* object;
        CCSprite* icon = nullptr; ///< made when it first comes near
    };
    struct Fields {
        std::vector<Entry> triggers;
        CCNode* overlay = nullptr;
        CCDrawNode* lines = nullptr;
    };

    void collect(Fields& f) {
        f.overlay = CCNode::create();
        f.lines = CCDrawNode::create();
        f.lines->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
        f.overlay->addChild(f.lines, -1);
        m_objectLayer->addChild(f.overlay, 9999);
        for (auto* object : CCArrayExt<GameObject*>(m_objects)) {
            if (!object->m_isTrigger) continue;
            if (auto* trigger = typeinfo_cast<EffectGameObject*>(object)) f.triggers.push_back({trigger});
        }
    }

    static CCSprite* makeIcon(int objectID) {
        auto* frame = ObjectToolbox::sharedState()->intKeyToFrame(objectID);
        auto* sprite = frame ? CCSprite::createWithSpriteFrameName(frame) : nullptr;
        return sprite ? sprite : CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        static auto& show = feature("level.triggers");
        static auto& opacity = option("level.triggers", "opacity");
        auto& f = *m_fields.self();
        if (!show.active()) {
            if (f.overlay) f.overlay->setVisible(false);
            return;
        }
        if (!m_objectLayer || !m_objects) return;
        if (!f.overlay) collect(f);
        f.overlay->setVisible(true);
        f.lines->clear();

        auto const size = CCDirector::get()->getWinSize();
        auto const a = m_objectLayer->convertToNodeSpace({0, 0});
        auto const b = m_objectLayer->convertToNodeSpace({size.width, size.height});
        float const left = std::min(a.x, b.x) - 60, right = std::max(a.x, b.x) + 60;
        float const bottom = std::min(a.y, b.y), top = std::max(a.y, b.y);
        for (auto& [object, icon] : f.triggers) {
            auto const at = object->getPosition();
            bool const visible = at.x > left && at.x < right && !object->m_isGroupDisabled;
            if (!visible) {
                if (icon) icon->setVisible(false);
                continue;
            }
            if (!icon) {
                icon = makeIcon(object->m_objectID);
                if (!icon) continue;
                f.overlay->addChild(icon);
            }
            icon->setVisible(true);
            icon->setPosition(at);
            icon->setOpacity(static_cast<GLubyte>(opacity.asFloat() * 255));
            if (!object->m_isTouchTriggered && !object->m_isSpawnTriggered) {
                f.lines->drawSegment({at.x, bottom}, {at.x, top}, 0.4f, {1, 1, 1, opacity.asFloat() * 0.35f});
            }
        }
    }
};
