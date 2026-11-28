#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include "Common.hpp"
#include "Drone.hpp"
#include "Overlay.hpp"

using namespace geode::prelude;

// =====================================================================================
//  shared helpers (declared in Common.hpp)
// =====================================================================================

namespace cosmic {

    // The vanilla game variable that makes the game draw its real collision boxes.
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

// =====================================================================================
//  Main menu: create the persistent overlay once
// =====================================================================================

class $modify(CosmicMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        static bool created = false;
        if (!created) {
            created = true;
            cosmic::loadFlags();

            if (auto overlay = CosmicOverlay::create()) {
                // keeps the overlay alive and re-attaches it to every new scene
                SceneManager::get()->keepAcrossScenes(overlay);
                if (!overlay->getParent()) {
                    if (auto scene = CCDirector::sharedDirector()->getRunningScene()) {
                        scene->addChild(overlay, 10000);
                    }
                }
            }
        }
        return true;
    }
};

// =====================================================================================
//  Freeze: while the drone is on its way, the level stands still
// =====================================================================================

class $modify(CosmicBaseLayer, GJBaseGameLayer) {
    void update(float dt) {
        if (cosmic::flags().freeze) return;
        GJBaseGameLayer::update(dt);
    }
};

// =====================================================================================
//  Gameplay features
// =====================================================================================

class $modify(CosmicPlayLayer, PlayLayer) {
    struct Fields {
        bool droneActive = false;  // a drone death is in progress (until the next reset)
        bool realDeath = false;    // we are calling the original destroyPlayer ourselves
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        cosmic::flags().freeze = false;
        // "Show Hitboxes": the game reads this variable while the level is being set up
        if (cosmic::flags().hitboxes) {
            GameManager::get()->setGameVariable("0166", true);
        }
        return PlayLayer::init(level, useReplay, dontCreateObjects);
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

    // "Suicide": die the instant an attempt starts, over and over
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto& fl = cosmic::flags();
        if (!fl.suicide || fl.freeze || m_fields->droneActive) return;
        if (!m_player1 || m_player1->m_isDead) return;
        this->destroyPlayer(m_player1, nullptr);
    }

    // "Drone Death": hold the death, let a drone fly in, and only die when it hits
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& fl = cosmic::flags();
        if (!fl.drone || m_fields->realDeath || m_fields->droneActive || !player || player->m_isDead) {
            PlayLayer::destroyPlayer(player, object);
            return;
        }

        m_fields->droneActive = true;
        fl.freeze = true;

        // where is the icon on screen, and how big is one level unit?
        auto* parent = player->getParent();
        CCPoint local = player->getPosition();
        CCPoint worldA = parent->convertToWorldSpace(local);
        CCPoint worldB = parent->convertToWorldSpace(ccp(local.x + 30.f, local.y));
        float unit = ccpDistance(worldA, worldB) / 30.f;
        CCPoint target = this->convertToNodeSpace(worldA);

        auto drone = DroneNode::create(target, unit);
        if (!drone) {  // should never happen, but never leave the player frozen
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
