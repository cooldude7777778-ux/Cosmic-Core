#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#if __has_include(<Geode/ui/SceneManager.hpp>)
#include <Geode/ui/SceneManager.hpp>
#define COSMIC_SCENE_MANAGER 1
#elif __has_include(<Geode/utils/SceneManager.hpp>)
#include <Geode/utils/SceneManager.hpp>
#define COSMIC_SCENE_MANAGER 1
#elif __has_include(<Geode/loader/SceneManager.hpp>)
#include <Geode/loader/SceneManager.hpp>
#define COSMIC_SCENE_MANAGER 1
#endif

#include "Common.hpp"
#include "Drone.hpp"
#include "Overlay.hpp"

using namespace geode::prelude;

namespace cosmic {

    static constexpr char const* kHitboxVar = "0166";

    void loadFlags() {
        auto* mod = Mod::get();
        auto& f = flags();
        f.hitboxes = mod->getSavedValue<bool>(kKeys[0], false);
        f.suicide = mod->getSavedValue<bool>(kKeys[1], false);
        f.drone = mod->getSavedValue<bool>(kKeys[2], false);
    }

    void setFlag(int i, bool value) {
        auto& f = flags();
        switch (i) {
            case 0:
                f.hitboxes = value;
                GameManager::get()->setGameVariable(kHitboxVar, value);
                break;
            case 1: f.suicide = value; break;
            default: f.drone = value; break;
        }
        Mod::get()->setSavedValue<bool>(kKeys[i], value);
    }

    void playSfx(std::string_view file, float volume) {
        FMODAudioEngine::sharedEngine()->playEffect(std::string(file), 1.f, 0.f, volume);
    }

}  // namespace cosmic

class $modify(CosmicMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        static CosmicOverlay* overlay = nullptr;
        if (!overlay) {
            cosmic::loadFlags();
            overlay = CosmicOverlay::create();
            if (overlay) {
                overlay->retain();
#ifdef COSMIC_SCENE_MANAGER
                SceneManager::get()->keepAcrossScenes(overlay);
#endif
            }
        }

#ifndef COSMIC_SCENE_MANAGER
        if (overlay) {
            if (overlay->getParent()) overlay->removeFromParentAndCleanup(false);
            this->addChild(overlay, 10000);
        }
#endif
        return true;
    }
};

class $modify(CosmicBaseLayer, GJBaseGameLayer) {
    void update(float dt) {
        if (cosmic::flags().freeze) return;
        GJBaseGameLayer::update(dt);
    }
};

class $modify(CosmicPlayLayer, PlayLayer) {
    struct Fields {
        bool droneActive = false;
        bool realDeath = false;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        cosmic::flags().freeze = false;
        if (cosmic::flags().hitboxes) {
            GameManager::get()->setGameVariable("0166", true);
        }
        return PlayLayer::init(level, dontCreateObjects);
    }

    void resetLevel() {
        m_fields->droneActive = false;
        cosmic::flags().freeze = false;
        PlayLayer::resetLevel();
    }

    void onQuit() {
        cosmic::flags().freeze = false;
        PlayLayer::onQuit();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto& fl = cosmic::flags();
        if (!fl.suicide || fl.freeze || m_fields->droneActive) return;
        if (!m_player1 || m_player1->m_isDead) return;
        this->destroyPlayer(m_player1, nullptr);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& fl = cosmic::flags();
        if (!fl.drone || m_fields->realDeath || m_fields->droneActive || !player || player->m_isDead) {
            PlayLayer::destroyPlayer(player, object);
            return;
        }

        m_fields->droneActive = true;
        fl.freeze = true;

        auto* parent = player->getParent();
        CCPoint local = player->getPosition();
        CCPoint worldA = parent->convertToWorldSpace(local);
        CCPoint worldB = parent->convertToWorldSpace(ccp(local.x + 30.f, local.y));
        float unit = ccpDistance(worldA, worldB) / 30.f;
        CCPoint target = this->convertToNodeSpace(worldA);

        auto drone = DroneNode::create(target, unit);
        if (!drone) {
            fl.freeze = false;
            PlayLayer::destroyPlayer(player, object);
            return;
        }
        drone->onImpact = [this, player, object]() { this->finishDroneDeath(player, object); };
        this->addChild(drone, 9999);

        cosmic::playSfx("drone.wav"_spr, 0.9f);
    }

    void finishDroneDeath(PlayerObject* player, GameObject* object) {
        cosmic::flags().freeze = false;
        m_fields->realDeath = true;
        PlayLayer::destroyPlayer(player, object);
        m_fields->realDeath = false;
        cosmic::playSfx("explosion.wav"_spr, 1.0f);
    }
};
