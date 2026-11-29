#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <cmath>
#include <string>
#include <unordered_map>

#include "Common.hpp"
#include "Drone.hpp"
#include "Overlay.hpp"

using namespace geode::prelude;

// =====================================================================================
//  sound lookup: find the packaged .wav on disk, whatever this Geode version calls its dirs
// =====================================================================================

namespace {

    // dir / rel -> string, for whichever path type this Geode version uses.
    // Every check below depends on the template parameter, so unsupported branches are simply skipped.
    template <class P>
    std::string joinPath(P const& dir, std::string const& rel) {
        if constexpr (requires { (dir / rel).string(); }) {
            return (dir / rel).string();
        } else if constexpr (requires { std::string((dir / rel).c_str()); }) {
            return std::string((dir / rel).c_str());
        } else if constexpr (requires { (dir / rel).toStdPath().string(); }) {
            return (dir / rel).toStdPath().string();
        } else {
            return {};
        }
    }

    bool fileExists(std::string const& path) {
        return !path.empty() && CCFileUtils::sharedFileUtils()->isFileExist(path.c_str());
    }

    // `file` arrives as "<mod id>/name.wav" (from the _spr literal)
    std::string resolveSfx(std::string const& file) {
        auto slash = file.rfind('/');
        std::string plain = slash == std::string::npos ? file : file.substr(slash + 1);
        auto dir = Mod::get()->getResourcesDir();
        std::string id(Mod::get()->getID());
        for (auto const& rel : {plain, id + "/" + plain}) {
            auto abs = joinPath(dir, rel);
            if (fileExists(abs)) return abs;
        }
        log::warn("Cosmic Core: sound file not found on disk, trying by name: {}", file);
        return file;
    }

    // The game's anti-cheat spike triggers destroyPlayer without a real death; never react to it.
    template <class L>
    bool isAnticheatSpike(L* layer, GameObject* object) {
        if constexpr (requires { layer->m_anticheatSpike; }) {
            return object != nullptr && object == layer->m_anticheatSpike;
        } else {
            return false;
        }
    }

}  // namespace

// =====================================================================================
//  shared helpers (declared in Common.hpp)
// =====================================================================================

namespace cosmic {

    void loadFlags() {
        auto* mod = Mod::get();
        auto& f = flags();

        // One-time reset: earlier versions stored the toggles under different indices, which could
        // leave Suicide or Drone Death switched on without the menu showing it.
        constexpr int kCfgVersion = 2;
        if (mod->getSavedValue<int>("cfg-version", 0) < kCfgVersion) {
            mod->setSavedValue<bool>(kKeys[0], false);
            mod->setSavedValue<bool>(kKeys[1], false);
            mod->setSavedValue<int>("cfg-version", kCfgVersion);
        }

        f.suicide = mod->getSavedValue<bool>(kKeys[0], false);
        f.drone = mod->getSavedValue<bool>(kKeys[1], false);
    }

    void setFlag(int i, bool value) {
        auto& f = flags();
        if (i == 0) f.suicide = value;
        else f.drone = value;
        Mod::get()->setSavedValue<bool>(kKeys[i], value);
    }

    void playSfx(std::string_view file, float volume) {
        static std::unordered_map<std::string, std::string> cache;
        std::string name(file);
        auto it = cache.find(name);
        if (it == cache.end()) it = cache.emplace(name, resolveSfx(name)).first;
        FMODAudioEngine::sharedEngine()->playEffect(it->second, 1.f, 0.f, volume);
    }

}  // namespace cosmic

// =====================================================================================
//  Keeps the overlay alive and attached to whatever scene is currently running.
//  (Works on every Geode version: no SceneManager needed.)
// =====================================================================================

class OverlayWatcher : public CCObject {
public:
    CosmicOverlay* overlay = nullptr;

    void tick(float) {
        if (!overlay) return;
        auto* scene = CCDirector::sharedDirector()->getRunningScene();
        if (!scene) return;
        if (typeinfo_cast<CCTransitionScene*>(scene)) return;  // wait for the transition to finish
        if (overlay->getParent() == scene) return;

        if (overlay->getParent()) overlay->removeFromParentAndCleanup(false);
        scene->addChild(overlay, 10000);
    }
};

static void startOverlay() {
    static bool started = false;
    if (started) return;
    started = true;

    cosmic::loadFlags();

    auto* overlay = CosmicOverlay::create();
    if (!overlay) return;
    overlay->retain();  // we own it for the whole game session

    auto* watcher = new OverlayWatcher();
    watcher->overlay = overlay;
    CCDirector::sharedDirector()->getScheduler()->scheduleSelector(schedule_selector(OverlayWatcher::tick), watcher,
                                                                   0.f, kCCRepeatForever, 0.f, false);
}

class $modify(CosmicMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        startOverlay();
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
        float attemptTime = 0.f;   // seconds of gameplay in this attempt
        float startX = 0.f;        // where the player was when the attempt began
    };

    // Has the attempt really started? (the player ran `distance` units, or `maxWait` seconds passed)
    bool hasRun(float distance, float maxWait) {
        if (m_fields->attemptTime >= maxWait) return true;
        return m_player1 && std::fabs(m_player1->getPositionX() - m_fields->startX) >= distance;
    }

    void resetLevel() {
        m_fields->droneActive = false;
        cosmic::flags().freeze = false;
        PlayLayer::resetLevel();
        m_fields->attemptTime = 0.f;
        m_fields->startX = m_player1 ? m_player1->getPositionX() : 0.f;
    }

    void onQuit() {
        cosmic::flags().freeze = false;
        PlayLayer::onQuit();
    }

    // "Suicide": die at the start of every attempt, over and over
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto& fl = cosmic::flags();
        if (fl.freeze || m_fields->droneActive) return;
        m_fields->attemptTime += dt;

        if (!fl.suicide) return;
        if (!m_player1 || m_player1->m_isDead) return;
        // With Drone Death on, let the player visibly start running first, so the drone
        // arrives during the attempt instead of before the level even begins.
        if (fl.drone && !this->hasRun(60.f, 2.0f)) return;
        this->destroyPlayer(m_player1, nullptr);
    }

    // "Drone Death": hold the death, let a drone fly in, and only die when it hits
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& fl = cosmic::flags();
        bool plain = !fl.drone || m_fields->realDeath || m_fields->droneActive || !player || player->m_isDead ||
                     isAnticheatSpike(this, object) ||  // not a real death
                     !this->hasRun(8.f, 2.0f);          // never before the attempt has really started
        if (plain) {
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
