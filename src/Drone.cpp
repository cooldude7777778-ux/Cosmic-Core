#include "Drone.hpp"
#include "Fx.hpp"

using namespace geode::prelude;
using namespace fx;

namespace {

    // keep in sync with the length of resources/drone.wav (the buzz crescendos into the impact)
    constexpr float kFlight = 1.0f;
    constexpr float kBoomLife = 1.35f;

    // 1 = fresh/white-hot ... 0 = cold/purple
    ccColor4F heat(float f, float a) {
        ccColor4F c;
        if (f > 0.66f) c = mix(c4(1.00f, 0.72f, 0.30f), c4(1.00f, 0.97f, 0.88f), (f - 0.66f) / 0.34f);
        else if (f > 0.33f) c = mix(c4(0.85f, 0.30f, 0.65f), c4(1.00f, 0.72f, 0.30f), (f - 0.33f) / 0.33f);
        else c = mix(c4(0.35f, 0.15f, 0.80f), c4(0.85f, 0.30f, 0.65f), f / 0.33f);
        c.a = a;
        return c;
    }

}  // namespace

DroneNode* DroneNode::create(CCPoint target, float unit) {
    auto ret = new DroneNode();
    if (ret && ret->init(target, unit)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool DroneNode::init(CCPoint target, float unit) {
    if (!CCNode::init()) return false;

    m_win = CCDirector::sharedDirector()->getWinSize();
    m_target = target;
    m_unit = std::max(0.2f, unit);

    // the drone arrives from somewhere in the upper half of the screen
    float a = frange(25.f, 155.f) * kPi / 180.f;
    m_dir = ccp(std::cos(a), std::sin(a));
    m_perp = ccp(-m_dir.y, m_dir.x);
    m_startDist = std::max(m_win.width, m_win.height) * 0.75f;
    m_pos = pathPoint(0.f);
    m_heading = std::atan2(m_target.y - m_pos.y, m_target.x - m_pos.x);

    m_smoke = CCDrawNode::create();
    this->addChild(m_smoke, 0);

    m_trail = CCDrawNode::create();
    additive(m_trail);
    this->addChild(m_trail, 1);

    m_body = CCNode::create();
    this->addChild(m_body, 2);
    m_bodyDraw = CCDrawNode::create();
    m_body->addChild(m_bodyDraw, 0);
    m_bodyGlow = CCDrawNode::create();
    additive(m_bodyGlow);
    m_body->addChild(m_bodyGlow, 1);

    m_fx = CCDrawNode::create();
    additive(m_fx);
    this->addChild(m_fx, 3);

    this->scheduleUpdate();
    return true;
}

CCPoint DroneNode::pathPoint(float u) const {
    constexpr float hover = 150.f;
    float dist;
    if (u < 0.5f) {
        dist = lerpf(m_startDist, hover, easeOutCubic(u / 0.5f));  // swoops in and settles
    } else {
        float k = (u - 0.5f) / 0.5f;
        dist = lerpf(hover, 0.f, k * k * k);  // then dives, accelerating
    }
    float sway = std::sin(u * 11.f) * 16.f * std::pow(1.f - u, 1.2f);
    return ccp(m_target.x + m_dir.x * dist + m_perp.x * sway, m_target.y + m_dir.y * dist + m_perp.y * sway);
}

void DroneNode::update(float dt) {
    dt = std::min(dt, 0.05f);
    m_time += dt;
    if (m_phase == Phase::Fly) updateFlight(dt);
    else updateBoom(dt);
}

// -------------------------------------------------------------------------------------
//  flight
// -------------------------------------------------------------------------------------

void DroneNode::updateFlight(float dt) {
    m_flightT += dt;
    float u = clamp01(m_flightT / kFlight);
    m_pos = pathPoint(u);

    float dx = m_target.x - m_pos.x, dy = m_target.y - m_pos.y;
    if (dx * dx + dy * dy > 4.f) m_heading = std::atan2(dy, dx);

    float bank = 8.f * std::sin(m_time * 5.f) * (1.f - u);
    float s = m_unit * (0.75f + 0.60f * u);
    m_body->setPosition(m_pos);
    m_body->setScale(s);
    m_body->setRotation(-m_heading * 180.f / kPi + bank);

    m_rotor += dt * 55.f;
    drawBody(u);

    // thruster trail
    m_trailPts.push_back(m_pos);
    if (m_trailPts.size() > 18) m_trailPts.erase(m_trailPts.begin());
    m_trail->clear();
    size_t n = m_trailPts.size();
    for (size_t i = 0; i < n; i++) {
        float f = static_cast<float>(i + 1) / static_cast<float>(n);
        ccColor4F col = mix(c4(0.55f, 0.28f, 1.f), c4(1.f, 0.55f, 0.90f), f);
        m_trail->drawDot(m_trailPts[i], (1.2f + 3.2f * f) * s, c4(col.r, col.g, col.b, f * f * 0.45f));
    }
    drawLockOn(m_pos, u);

    if (u >= 1.f) explode();
}

void DroneNode::drawBody(float u) {
    m_bodyDraw->clear();
    m_bodyGlow->clear();

    // four arms in an X; the nose points along +x
    constexpr float ax[4] = {13.f, 13.f, -13.f, -13.f};
    constexpr float ay[4] = {9.f, -9.f, 9.f, -9.f};

    for (int i = 0; i < 4; i++) {
        m_bodyDraw->drawSegment(ccp(0, 0), ccp(ax[i], ay[i]), 1.5f, c4(0.30f, 0.26f, 0.44f));
    }
    for (int i = 0; i < 4; i++) {
        CCPoint e = ccp(ax[i], ay[i]);
        // motion-blurred rotor disc + two blades
        m_bodyDraw->drawDot(e, 8.6f, c4(0.62f, 0.45f, 1.00f, 0.15f));
        m_bodyDraw->drawDot(e, 2.4f, c4(0.10f, 0.08f, 0.18f));
        for (int b = 0; b < 2; b++) {
            float ang = m_rotor * (i % 2 ? -1.f : 1.f) + b * kPi;
            m_bodyDraw->drawSegment(e, ccp(e.x + std::cos(ang) * 8.2f, e.y + std::sin(ang) * 8.2f), 0.6f,
                                    c4(0.80f, 0.74f, 1.00f, 0.75f));
        }
        m_bodyGlow->drawDot(e, 10.f, c4(0.55f, 0.35f, 1.f, 0.07f));
    }

    // hull
    m_bodyDraw->drawDot(ccp(0, 0), 9.8f, c4(0.34f, 0.22f, 0.58f));
    m_bodyDraw->drawDot(ccp(0, 0), 8.4f, c4(0.09f, 0.07f, 0.17f));
    m_bodyDraw->drawDot(ccp(-2.2f, 2.6f), 3.2f, c4(0.34f, 0.28f, 0.56f, 0.55f));

    // red eye, blinking faster as it closes in
    float blink = 0.65f + 0.35f * std::sin(m_time * (14.f + 26.f * u));
    CCPoint eye = ccp(4.2f, 0.f);
    m_bodyDraw->drawDot(eye, 3.7f, c4(0.18f, 0.02f, 0.06f));
    m_bodyDraw->drawDot(eye, 2.7f, c4(1.00f, 0.12f, 0.28f, 0.55f + 0.45f * blink));
    m_bodyDraw->drawDot(ccp(4.9f, 0.9f), 0.9f, c4(1.f, 0.9f, 0.92f, 0.9f));
    m_bodyGlow->drawDot(eye, 9.5f, c4(1.f, 0.10f, 0.25f, 0.12f + 0.16f * blink));
}

void DroneNode::drawLockOn(CCPoint pos, float u) {
    if (u < 0.10f) return;
    float a = clamp01((u - 0.10f) / 0.18f);

    // targeting laser from the eye to the icon
    float s = m_unit * (0.75f + 0.60f * u);
    CCPoint eye = ccp(pos.x + std::cos(m_heading) * 4.2f * s, pos.y + std::sin(m_heading) * 4.2f * s);
    float flicker = std::sin(m_time * 42.f) > -0.2f ? 1.f : 0.35f;
    m_trail->drawSegment(eye, m_target, 0.7f, c4(1.f, 0.12f, 0.28f, 0.30f * a * flicker));

    // reticle that tightens around the icon
    float rr = m_unit * (28.f - 10.f * u);
    ring(m_trail, m_target, rr, 1.3f, c4(1.f, 0.25f, 0.40f, 0.85f * a), 32);
    for (int k = 0; k < 4; k++) {
        float ang = m_time * 2.2f + k * kPi / 2.f;
        float c = std::cos(ang), sn = std::sin(ang);
        m_trail->drawSegment(ccp(m_target.x + c * rr * 0.65f, m_target.y + sn * rr * 0.65f),
                             ccp(m_target.x + c * rr * 1.35f, m_target.y + sn * rr * 1.35f), 0.9f,
                             c4(1.f, 0.35f, 0.5f, 0.8f * a));
    }
}

// -------------------------------------------------------------------------------------
//  explosion
// -------------------------------------------------------------------------------------

void DroneNode::explode() {
    m_phase = Phase::Boom;
    m_boomT = 0.f;
    m_body->setVisible(false);
    m_trail->clear();

    float s = m_unit;
    auto burst = [&](int count, float spMin, float spMax, float lifeMin, float lifeMax, float sizeMin,
                     float sizeMax, int kind) {
        for (int i = 0; i < count; i++) {
            float ang = frange(0.f, 2.f * kPi);
            float sp = frange(spMin, spMax) * s;
            Spark sp_;
            sp_.p = m_target;
            sp_.v = ccp(std::cos(ang) * sp, std::sin(ang) * sp);
            sp_.life = 0.f;
            sp_.maxLife = frange(lifeMin, lifeMax);
            sp_.size = frange(sizeMin, sizeMax);
            sp_.spin = frange(0.f, 2.f * kPi);
            sp_.kind = kind;
            m_sparks.push_back(sp_);
        }
    };
    burst(42, 110.f, 430.f, 0.22f, 0.65f, 1.0f, 1.8f, 0);  // fast spark streaks
    burst(24, 30.f, 190.f, 0.50f, 1.15f, 2.0f, 4.5f, 1);   // glowing embers
    burst(7, 70.f, 210.f, 0.75f, 1.10f, 3.0f, 4.6f, 2);    // drone debris

    for (int i = 0; i < 10; i++) {
        Puff p;
        float ang = frange(0.f, 2.f * kPi), r = frange(0.f, 22.f) * s;
        p.offset = ccp(std::cos(ang) * r, std::sin(ang) * r);
        p.delay = frange(0.f, 0.14f);
        p.size = frange(12.f, 24.f);
        m_puffs.push_back(p);
    }

    if (onImpact) onImpact();
}

void DroneNode::updateBoom(float dt) {
    m_boomT += dt;
    float s = m_unit;
    float t = m_boomT;

    m_fx->clear();
    m_smoke->clear();

    // screen flash
    float fl = std::max(0.f, 1.f - t / 0.38f);
    if (fl > 0.f) {
        CCPoint q[4] = {ccp(0, 0), ccp(m_win.width, 0), ccp(m_win.width, m_win.height), ccp(0, m_win.height)};
        m_fx->drawPolygon(q, 4, c4(0.78f, 0.58f, 1.f, 0.42f * fl * fl), 0.f, ccc4f(0, 0, 0, 0));
    }

    // fireball
    float cf = t / 0.48f;
    if (cf < 1.f) {
        float radius = (12.f + 78.f * easeOutCubic(cf)) * s;
        float al = 1.f - cf;
        for (int k = 0; k < 5; k++) {
            m_fx->drawDot(m_target, radius * (1.f - k * 0.17f),
                          c4(1.f, 0.50f + 0.10f * k, 0.18f + 0.17f * k, 0.20f * al));
        }
        m_fx->drawDot(m_target, radius * 0.36f, c4(1.f, 0.96f, 0.90f, 0.75f * al));
    }

    // shock rings
    float r1 = t / 0.60f;
    if (r1 < 1.f) {
        float a = 1.f - r1;
        ring(m_fx, m_target, (10.f + 165.f * easeOutCubic(r1)) * s, 0.6f + 4.f * a, c4(0.78f, 0.52f, 1.f, 0.90f * a), 56);
    }
    float r2 = (t - 0.07f) / 0.50f;
    if (r2 > 0.f && r2 < 1.f) {
        float a = 1.f - r2;
        ring(m_fx, m_target, (6.f + 105.f * easeOutCubic(r2)) * s, 0.5f + 2.5f * a, c4(1.f, 0.72f, 0.42f, 0.80f * a), 48);
    }

    // sparks / embers / debris
    for (size_t i = 0; i < m_sparks.size();) {
        auto& p = m_sparks[i];
        p.life += dt;
        if (p.life >= p.maxLife) {
            m_sparks.erase(m_sparks.begin() + static_cast<long>(i));
            continue;
        }
        float drag = std::max(0.f, 1.f - (p.kind == 0 ? 2.4f : 1.5f) * dt);
        p.v = ccp(p.v.x * drag, p.v.y * drag);
        if (p.kind != 0) p.v.y -= 150.f * s * dt;
        p.p = ccp(p.p.x + p.v.x * dt, p.p.y + p.v.y * dt);
        float f = 1.f - p.life / p.maxLife;

        if (p.kind == 0) {
            m_fx->drawSegment(p.p, ccp(p.p.x - p.v.x * 0.030f, p.v.y * -0.030f + p.p.y), 0.35f + p.size * 0.5f * f,
                              heat(f, f));
        } else if (p.kind == 1) {
            m_fx->drawDot(p.p, p.size * (0.35f + 0.65f * f) * s, heat(f, 0.9f * f));
            m_fx->drawDot(p.p, p.size * 2.4f * s * f, heat(f, 0.10f * f));
        } else {
            p.spin += dt * 16.f;
            float c = std::cos(p.spin) * p.size * 1.4f * s, sn = std::sin(p.spin) * p.size * 1.4f * s;
            m_smoke->drawSegment(ccp(p.p.x - c, p.p.y - sn), ccp(p.p.x + c, p.p.y + sn), 1.1f * s,
                                 c4(0.32f, 0.26f, 0.48f, clamp01(f * 1.6f)));
            m_fx->drawDot(p.p, p.size * 1.6f * s * f, heat(f, 0.22f * f));
        }
    }

    // smoke puffs
    for (auto const& pf : m_puffs) {
        float age = t - pf.delay;
        if (age <= 0.f || age >= 1.0f) continue;
        float e = easeOutCubic(age);
        float radius = pf.size * s * (0.4f + 1.1f * e);
        float a = 0.38f * std::pow(1.f - age, 1.5f);
        m_smoke->drawDot(ccp(m_target.x + pf.offset.x, m_target.y + pf.offset.y + 14.f * age * s), radius,
                         c4(0.06f, 0.03f, 0.12f, a));
    }

    if (t >= kBoomLife) {
        this->unscheduleUpdate();
        this->removeFromParentAndCleanup(true);
    }
}
