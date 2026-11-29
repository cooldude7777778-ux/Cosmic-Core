#pragma once

#include "Common.hpp"
#include <functional>
#include <vector>

using namespace geode::prelude;

// A kamikaze drone: locks on to the player's icon, dives in, and explodes.
// Add it as a child of the PlayLayer. `onImpact` fires the moment it hits.
class DroneNode : public CCNode {
public:
    // target: icon position in the parent's coordinate space; unit: on-screen size of 1 level unit
    static DroneNode* create(CCPoint target, float unit);

    std::function<void()> onImpact;

protected:
    enum class Phase { Fly, Boom };

    struct Spark {
        CCPoint p, v;
        float life, maxLife, size, spin;
        int kind;  // 0 = spark streak, 1 = ember, 2 = debris chunk
    };
    struct Puff {
        CCPoint offset;
        float delay, size;
    };

    bool init(CCPoint target, float unit);
    void update(float dt) override;

    CCPoint pathPoint(float u) const;
    void updateFlight(float dt);
    void updateBoom(float dt);
    void explode();
    void drawBody(float u);
    void drawLockOn(CCPoint pos, float u);

    Phase m_phase = Phase::Fly;
    CCSize m_win;
    CCPoint m_target;
    CCPoint m_dir;       // unit vector from target towards the drone's start point
    CCPoint m_perp;
    CCPoint m_pos;
    float m_unit = 1.f;
    float m_heading = 0.f;  // radians, nose direction
    float m_time = 0.f;     // total node time
    float m_flightT = 0.f;  // seconds since spawn
    float m_boomT = 0.f;    // seconds since impact
    float m_rotor = 0.f;
    float m_startDist = 420.f;

    std::vector<CCPoint> m_trailPts;
    std::vector<Spark> m_sparks;
    std::vector<Puff> m_puffs;

    CCNode* m_body = nullptr;
    CCDrawNode* m_bodyDraw = nullptr;
    CCDrawNode* m_bodyGlow = nullptr;
    CCDrawNode* m_trail = nullptr;
    CCDrawNode* m_fx = nullptr;
    CCDrawNode* m_smoke = nullptr;
};
