#include "Overlay.hpp"
#include "Fx.hpp"

using namespace geode::prelude;
using namespace fx;

namespace {

    // --- layout (design units; the game's screen is 320 units tall)
    constexpr float kW = 310.f;       // panel width
    constexpr float kH = 170.f;       // panel height
    constexpr float kCorner = 18.f;   // panel corner radius
    constexpr float kOrbR = 24.f;     // orb radius
    constexpr float kHoleR = 22.f;    // black hole event-horizon radius
    constexpr float kRowY[2] = {84.f, 40.f};
    constexpr float kRowH = 38.f;
    constexpr float kToggleX = kW - 62.f;

    // --- timings
    constexpr float kOpenDur = 0.62f;
    constexpr float kCloseDur = 1.58f;

    struct RowInfo {
        char const* name;
        char const* caption;
        ccColor4F accent;
    };

    RowInfo const kRows[2] = {
        {"Suicide", "die instantly, every attempt", {1.00f, 0.35f, 0.58f, 1.f}},
        {"Drone Death", "freeze... then a drone strikes", {1.00f, 0.72f, 0.30f, 1.f}},
    };

    // vertical gradient for the panel background, t: 0 = bottom, 1 = top
    ccColor4F panelGradient(float t) {
        ccColor4F top = c4(0.33f, 0.08f, 0.58f);
        ccColor4F mid = c4(0.17f, 0.05f, 0.40f);
        ccColor4F bot = c4(0.035f, 0.025f, 0.15f);
        return t > 0.5f ? mix(mid, top, (t - 0.5f) * 2.f) : mix(bot, mid, t * 2.f);
    }

    void drawGradientPanel(CCDrawNode* d, float w, float h, float r) {
        constexpr int n = 72;
        float sh = h / n;
        auto inset = [&](float y) {
            float dy = 0.f;
            if (y < r) dy = r - y;
            else if (y > h - r) dy = y - (h - r);
            return r - std::sqrt(std::max(0.f, r * r - dy * dy));
        };
        for (int i = 0; i < n; i++) {
            float y0 = i * sh;
            float y1 = std::min(h, y0 + sh + 0.8f);  // slight overlap hides seams
            float in0 = inset(y0), in1 = inset(y1);
            CCPoint q[4] = {ccp(in0, y0), ccp(w - in0, y0), ccp(w - in1, y1), ccp(in1, y1)};
            d->drawPolygon(q, 4, panelGradient((y0 + sh * 0.5f) / h), 0.f, ccc4f(0, 0, 0, 0));
        }
    }

    // true when the scene we are attached to contains a level (or the editor).
    // Checking the real scene is more reliable than global "current layer" pointers.
    bool sceneHasLevel(CCNode* scene) {
        auto* kids = scene->getChildren();
        if (!kids) return false;
        for (unsigned int i = 0; i < kids->count(); i++) {
            auto* child = static_cast<CCNode*>(kids->objectAtIndex(i));
            if (typeinfo_cast<PlayLayer*>(child) || typeinfo_cast<LevelEditorLayer*>(child)) return true;
        }
        return false;
    }

    ccColor4F starTint(int tint, float a) {
        switch (tint) {
            case 0: return c4(0.88f, 0.92f, 1.00f, a);
            case 1: return c4(0.82f, 0.62f, 1.00f, a);
            case 2: return c4(0.55f, 0.92f, 1.00f, a);
            default: return c4(1.00f, 0.68f, 0.92f, a);
        }
    }

}  // namespace

// =====================================================================================
//  creation
// =====================================================================================

CosmicOverlay* CosmicOverlay::create() {
    auto ret = new CosmicOverlay();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

void CosmicOverlay::onEnter() {
    CCLayer::onEnter();

    // When a scene is left, the game calls cleanup() on it and on its children, which
    // permanently unschedules update(). Re-schedule it every time we are attached again.
    this->unscheduleUpdate();
    this->scheduleUpdate();

    // start from a clean slate in the new scene
    m_touchOnBtn = false;
    m_dragged = false;
    m_pressRow = -1;
    snapClosed();
}

CCPoint CosmicOverlay::center() const {
    return ccp(m_win.width / 2.f, m_win.height / 2.f);
}

bool CosmicOverlay::init() {
    if (!CCLayer::init()) return false;

    m_win = CCDirector::sharedDirector()->getWinSize();
    this->setID("cosmic-overlay");

    // the orb starts in the middle of the screen
    m_home = center();
    m_btnPos = m_btnTarget = m_home;

    m_dim = CCLayerColor::create(ccc4(8, 0, 22, 0), m_win.width, m_win.height);
    m_dim->setVisible(false);
    this->addChild(m_dim, 0);

    buildPanel();
    buildHole();
    buildButton();

    // star field (positions live in panel space)
    for (int i = 0; i < 70; i++) {
        Star s;
        s.x = frange(10.f, kW - 10.f);
        s.y = frange(10.f, kH - 10.f);
        s.depth = frand();
        s.phase = frange(0.f, 2.f * kPi);
        s.size = frange(0.8f, 1.7f);
        s.tint = static_cast<int>(frand() * 3.99f);
        m_starData.push_back(s);
    }

    this->setTouchMode(kCCTouchesOneByOne);
    this->setTouchPriority(-9990);
    this->setTouchEnabled(true);
    this->scheduleUpdate();
    return true;
}

void CosmicOverlay::buildButton() {
    m_btn = CCNode::create();
    m_btn->setPosition(m_btnPos);
    this->addChild(m_btn, 10);

    // soft outer glow
    m_btnGlow = CCDrawNode::create();
    additive(m_btnGlow);
    for (int i = 0; i < 10; i++) {
        m_btnGlow->drawDot(ccp(0, 0), kOrbR * (2.05f - i * 0.1f), c4(0.55f, 0.25f, 1.f, 0.030f));
    }
    m_btn->addChild(m_btnGlow, 0);

    // core: concentric dots fake a radial gradient (deep violet edge -> bright center)
    auto core = CCDrawNode::create();
    for (int i = 0; i < 14; i++) {
        float t = i / 14.f;
        ccColor4F col = mix(c4(0.16f, 0.04f, 0.38f), c4(0.66f, 0.42f, 1.0f), t * t);
        core->drawDot(ccp(0, 0), kOrbR * (1.f - t * 0.93f), col);
    }
    m_btn->addChild(core, 1);

    // spiral galaxy arms (rotates)
    m_btnSpin = CCDrawNode::create();
    additive(m_btnSpin);
    for (int arm = 0; arm < 3; arm++) {
        for (int k = 0; k < 16; k++) {
            float a = arm * 2.f * kPi / 3.f + k * 0.30f;
            float r = kOrbR * (0.14f + 0.80f * k / 16.f);
            float alpha = 0.10f + 0.85f * (1.f - k / 16.f);
            m_btnSpin->drawDot(ccp(std::cos(a) * r, std::sin(a) * r), 1.9f - k * 0.075f,
                               c4(0.92f, 0.78f, 1.f, alpha));
        }
    }
    m_btnSpin->drawDot(ccp(0, 0), 3.6f, c4(1.f, 0.96f, 1.f, 0.95f));
    m_btn->addChild(m_btnSpin, 2);

    // tiny orbiting moon
    m_btnOrbit = CCDrawNode::create();
    additive(m_btnOrbit);
    m_btnOrbit->drawDot(ccp(kOrbR * 1.28f, 0), 3.4f, c4(0.45f, 0.9f, 1.f, 0.25f));
    m_btnOrbit->drawDot(ccp(kOrbR * 1.28f, 0), 1.8f, c4(0.75f, 0.97f, 1.f, 0.95f));
    m_btn->addChild(m_btnOrbit, 3);
}

void CosmicOverlay::buildPanel() {
    m_panel = CCNode::create();
    m_panel->setContentSize(CCSize(kW, kH));
    m_panel->setAnchorPoint(ccp(0.5f, 0.5f));
    m_panel->setPosition(center());
    m_panel->setVisible(false);
    this->addChild(m_panel, 3);

    auto outline = roundedRect(kW, kH, kCorner);
    auto n = static_cast<unsigned int>(outline.size());

    // outer glow
    auto glow = CCDrawNode::create();
    additive(glow);
    for (int i = 0; i < 4; i++) {
        glow->drawPolygon(outline.data(), n, ccc4f(0, 0, 0, 0), 3.f + i * 3.5f,
                          c4(0.55f, 0.25f, 1.f, 0.10f - i * 0.02f));
    }
    m_panel->addChild(glow, 0);

    // gradient body
    auto bg = CCDrawNode::create();
    drawGradientPanel(bg, kW, kH, kCorner);
    m_panel->addChild(bg, 1);

    // animated stars / nebula / meteors
    m_stars = CCDrawNode::create();
    additive(m_stars);
    m_panel->addChild(m_stars, 2);

    // rim light
    auto rim = CCDrawNode::create();
    additive(rim);
    rim->drawPolygon(outline.data(), n, ccc4f(0, 0, 0, 0), 1.5f, c4(0.80f, 0.58f, 1.f, 0.85f));
    rim->drawSegment(ccp(kCorner + 4, kH - 2.5f), ccp(kW - kCorner - 4, kH - 2.5f), 1.f, c4(1.f, 1.f, 1.f, 0.20f));
    m_panel->addChild(rim, 3);

    m_ui = CCDrawNode::create();
    m_panel->addChild(m_ui, 4);

    // labels
    m_title = CCLabelBMFont::create("COSMIC CORE", "bigFont.fnt");
    m_title->setScale(0.62f);
    m_title->setPosition(ccp(kW / 2.f, kH - 25.f));
    m_title->setColor(ccc3(226, 196, 255));
    m_panel->addChild(m_title, 5);

    auto sub = CCLabelBMFont::create("galactic toolkit  -  GD 2.2091", "chatFont.fnt");
    sub->setScale(0.55f);
    sub->setPosition(ccp(kW / 2.f, kH - 44.f));
    sub->setColor(ccc3(170, 140, 235));
    m_panel->addChild(sub, 5);

    for (int i = 0; i < cosmic::kFeatureCount; i++) {
        auto name = CCLabelBMFont::create(kRows[i].name, "bigFont.fnt");
        name->setScale(0.42f);
        name->setAnchorPoint(ccp(0.f, 0.5f));
        name->setPosition(ccp(54.f, kRowY[i] + 7.f));
        m_panel->addChild(name, 5);
        m_rowLabels[i] = name;

        auto cap = CCLabelBMFont::create(kRows[i].caption, "chatFont.fnt");
        cap->setScale(0.5f);
        cap->setAnchorPoint(ccp(0.f, 0.5f));
        cap->setPosition(ccp(54.f, kRowY[i] - 9.f));
        cap->setColor(ccc3(168, 148, 214));
        m_panel->addChild(cap, 5);
    }
}

void CosmicOverlay::buildHole() {
    m_hole = CCNode::create();
    m_hole->setVisible(false);
    this->addChild(m_hole, 6);

    m_holeFx = CCDrawNode::create();
    additive(m_holeFx);
    m_hole->addChild(m_holeFx, 0);

    m_holeCore = CCDrawNode::create();
    m_hole->addChild(m_holeCore, 1);

    m_holeRing = CCDrawNode::create();
    additive(m_holeRing);
    m_hole->addChild(m_holeRing, 2);
}

// =====================================================================================
//  touch
// =====================================================================================

bool CosmicOverlay::ccTouchBegan(CCTouch* touch, CCEvent*) {
    if (m_inLevel || m_showT < 0.5f) return false;

    auto wp = touch->getLocation();
    auto p = this->convertToNodeSpace(wp);
    m_dragged = false;
    m_touchOnBtn = false;
    m_pressRow = -1;

    if (ccpDistance(p, m_btnPos) <= kOrbR * 1.4f) {
        m_touchOnBtn = true;
        m_touchStart = p;
        m_grabOffset = ccp(m_btnPos.x - p.x, m_btnPos.y - p.y);
        return true;
    }
    if (m_state == State::Open) {
        m_pressRow = rowAt(wp);
        return true;  // the dimmed backdrop swallows stray taps
    }
    return m_state != State::Closed;  // swallow input during animations
}

void CosmicOverlay::ccTouchMoved(CCTouch* touch, CCEvent*) {
    if (!m_touchOnBtn || m_state != State::Closed) return;
    auto p = this->convertToNodeSpace(touch->getLocation());
    if (!m_dragged && ccpDistance(p, m_touchStart) > 9.f) m_dragged = true;
    if (m_dragged) {
        float m = kOrbR + 4.f;
        auto np = ccp(clampf(p.x + m_grabOffset.x, m, m_win.width - m),
                      clampf(p.y + m_grabOffset.y, m, m_win.height - m));
        m_btnPos = m_btnTarget = m_home = np;
    }
}

void CosmicOverlay::ccTouchEnded(CCTouch* touch, CCEvent*) {
    if (m_touchOnBtn) {
        if (!m_dragged) toggleGui();
    } else if (m_state == State::Open && m_pressRow >= 0) {
        if (rowAt(touch->getLocation()) == m_pressRow) onRowTapped(m_pressRow);
    }
    m_touchOnBtn = false;
    m_dragged = false;
    m_pressRow = -1;
}

void CosmicOverlay::ccTouchCancelled(CCTouch*, CCEvent*) {
    m_touchOnBtn = false;
    m_dragged = false;
    m_pressRow = -1;
}

int CosmicOverlay::rowAt(CCPoint worldPos) {
    auto lp = m_panel->convertToNodeSpace(worldPos);
    if (lp.x < 10.f || lp.x > kW - 10.f) return -1;
    for (int i = 0; i < cosmic::kFeatureCount; i++) {
        if (std::fabs(lp.y - kRowY[i]) <= kRowH / 2.f + 3.f) return i;
    }
    return -1;
}

void CosmicOverlay::onRowTapped(int row) {
    bool nv = !cosmic::getFlag(row);
    cosmic::setFlag(row, nv);
    cosmic::playSfx(nv ? "toggle_on.wav"_spr : "toggle_off.wav"_spr, 0.8f);
}

// =====================================================================================
//  state machine
// =====================================================================================

void CosmicOverlay::toggleGui() {
    if (m_state == State::Closed) openGui();
    else if (m_state == State::Open) closeGui();
}

void CosmicOverlay::openGui() {
    m_state = State::Opening;
    m_t = 0.f;
    m_panelStart = m_btnPos;

    // if the orb sits on top of where the panel will be, slide it to a dock beside the panel
    auto c = center();
    float hw = kW / 2.f + kOrbR + 10.f;
    float hh = kH / 2.f + kOrbR + 10.f;
    if (std::fabs(m_btnPos.x - c.x) < hw && std::fabs(m_btnPos.y - c.y) < hh) {
        float dx = std::min(c.x + kW / 2.f + kOrbR + 14.f, m_win.width - kOrbR - 6.f);
        m_btnTarget = ccp(dx, c.y + kH / 2.f - kOrbR - 4.f);
    } else {
        m_btnTarget = m_home;
    }

    m_panel->setVisible(true);
    m_dim->setVisible(true);
    m_hole->setVisible(true);
    m_holeScale = 0.f;
    m_swirl = -1.f;
    animateOpen(0.f);
    cosmic::playSfx("open.wav"_spr, 0.9f);
}

void CosmicOverlay::closeGui() {
    m_state = State::Closing;
    m_t = 0.f;
    m_pressRow = -1;
    m_hole->setVisible(true);
    m_holeScale = 0.f;
    m_ringT = -1.f;
    m_swirl = 0.f;
    cosmic::playSfx("close.wav"_spr, 0.9f);
}

void CosmicOverlay::snapClosed() {
    m_state = State::Closed;
    m_t = 0.f;
    m_panel->setVisible(false);
    m_dim->setVisible(false);
    m_hole->setVisible(false);
    m_holeScale = 0.f;
    m_ringT = -1.f;
    m_swirl = -1.f;
    m_btnTarget = m_home;
}

void CosmicOverlay::animateOpen(float u) {
    u = clamp01(u);
    float e = easeOutCubic(u);
    float b = easeOutBack(u);
    m_panel->setPosition(lerpP(m_panelStart, center(), e));
    m_panel->setScale(std::max(0.001f, b));
    m_panel->setRotation(-140.f * (1.f - e));
    m_dim->setOpacity(static_cast<GLubyte>(150.f * e));
    m_ringT = u;  // shockwave from the orb
}

void CosmicOverlay::animateClose(float t) {
    constexpr float tHoleGrow = 0.30f;
    constexpr float tSuckA = 0.20f, tSuckB = 1.05f;
    constexpr float tCollA = 1.02f, tCollB = 1.28f;

    // the black hole blooms, hungers, then implodes
    float grow = easeOutCubic(t / tHoleGrow);
    float coll = clamp01((t - tCollA) / (tCollB - tCollA));
    m_holeScale = grow * (t < tCollA ? 1.f : std::max(0.f, 1.f - easeInBack(coll)));

    // the panel is stretched ("spaghettified") and spirals into it
    float p = clamp01((t - tSuckA) / (tSuckB - tSuckA));
    float pe = p * p;
    m_panel->setVisible(p < 0.995f);
    m_panel->setPosition(lerpP(center(), m_btnPos, pe));
    m_panel->setScaleX(std::max(0.001f, std::pow(1.f - pe, 1.9f)));
    m_panel->setScaleY(std::max(0.001f, std::pow(1.f - pe, 0.85f)));
    m_panel->setRotation(520.f * std::pow(p, 1.5f));

    m_dim->setOpacity(static_cast<GLubyte>(150.f * (1.f - clamp01(t / 1.05f))));
    m_swirl = t;
    m_ringT = t > tCollB ? clamp01((t - tCollB) / 0.28f) : -1.f;
}

// =====================================================================================
//  per-frame
// =====================================================================================

void CosmicOverlay::update(float dt) {
    dt = std::min(dt, 0.05f);
    m_time += dt;

    // hide inside levels and the editor, so it never gets in the way of gameplay
    bool inLevel = false;
    if (auto* parent = this->getParent()) inLevel = sceneHasLevel(parent);
    if (inLevel != m_inLevel) {
        m_inLevel = inLevel;
        if (inLevel) {
            snapClosed();
            m_touchOnBtn = false;
        }
    }
    m_showT = clamp01(m_showT + (m_inLevel ? -4.5f : 4.5f) * dt);

    // animations
    if (m_state == State::Opening) {
        m_t += dt;
        animateOpen(m_t / kOpenDur);
        if (m_t >= kOpenDur) {
            animateOpen(1.f);
            m_state = State::Open;
            m_ringT = -1.f;
            m_hole->setVisible(false);
        }
    } else if (m_state == State::Closing) {
        m_t += dt;
        animateClose(m_t);
        if (m_t >= kCloseDur) snapClosed();
    }

    // orb movement (smoothly follows its target, unless the finger is dragging it)
    if (!(m_touchOnBtn && m_dragged)) {
        float k = 1.f - std::exp(-14.f * dt);
        m_btnPos = lerpP(m_btnPos, m_btnTarget, k);
    }
    m_btn->setPosition(m_btnPos);
    m_hole->setPosition(m_btnPos);

    // orb look
    bool open = m_state == State::Open || m_state == State::Opening;
    float press = (m_touchOnBtn && !m_dragged) ? 0.88f : 1.f;
    m_pressScale += (press - m_pressScale) * (1.f - std::exp(-18.f * dt));
    float pulse = 1.f + 0.045f * std::sin(m_time * 2.6f);
    bool shown = m_showT > 0.001f;
    m_btn->setVisible(shown);
    if (shown) {
        m_btn->setScale(std::max(0.001f, easeOutBack(m_showT)) * pulse * m_pressScale);
        m_btnSpin->setRotation(m_time * (open ? 150.f : 55.f));
        m_btnOrbit->setRotation(-m_time * (open ? 160.f : 80.f));
        m_btnGlow->setScale(1.f + 0.16f * std::sin(m_time * 3.1f + 1.f));
    }

    // toggle knobs ease toward their state
    for (int i = 0; i < cosmic::kFeatureCount; i++) {
        float target = cosmic::getFlag(i) ? 1.f : 0.f;
        m_knob[i] += (target - m_knob[i]) * (1.f - std::exp(-16.f * dt));
    }

    if (m_panel->isVisible()) {
        updateStars(dt);
        drawUi();
        // title shimmer: violet <-> cyan
        float s = 0.5f + 0.5f * std::sin(m_time * 1.7f);
        m_title->setColor(ccc3(static_cast<GLubyte>(lerpf(226, 170, s)), static_cast<GLubyte>(lerpf(190, 235, s)),
                               255));
        m_title->setScale(0.62f + 0.012f * std::sin(m_time * 3.f));
        for (int i = 0; i < cosmic::kFeatureCount; i++) {
            bool on = cosmic::getFlag(i);
            m_rowLabels[i]->setColor(on ? ccc3(255, 255, 255) : ccc3(214, 198, 244));
        }
    }
    if (m_hole->isVisible()) drawHole();
}

void CosmicOverlay::updateStars(float dt) {
    m_stars->clear();

    // nebula blobs (kept inside the panel so nothing leaks past the rounded edges)
    constexpr float nebR = 46.f;
    ccColor4F nebCol[3] = {c4(0.70f, 0.22f, 0.98f, 0.020f), c4(0.22f, 0.40f, 1.00f, 0.020f),
                           c4(0.98f, 0.28f, 0.62f, 0.016f)};
    for (int j = 0; j < 3; j++) {
        float cx = kW * (0.22f + 0.28f * j) + 36.f * std::sin(m_time * 0.21f + j * 2.1f);
        float cy = kH * (0.68f - 0.22f * j) + 20.f * std::cos(m_time * 0.17f + j * 1.3f);
        cx = clampf(cx, nebR + 4.f, kW - nebR - 4.f);
        cy = clampf(cy, nebR + 4.f, kH - nebR - 4.f);
        for (int k = 0; k < 6; k++) {
            auto col = nebCol[j];
            m_stars->drawDot(ccp(cx, cy), nebR - k * 6.5f, col);
        }
    }

    // stars: parallax drift, twinkle, wrap around
    for (auto& s : m_starData) {
        float speed = 5.f + 38.f * s.depth;
        s.x -= speed * dt * 0.95f;
        s.y -= speed * dt * 0.35f;
        if (s.x < 10.f) s.x += kW - 20.f;
        if (s.y < 10.f) s.y += kH - 20.f;

        float tw = 0.55f + 0.45f * std::sin(m_time * (1.2f + 2.f * s.depth) + s.phase);
        float a = tw * (0.30f + 0.70f * s.depth);
        float r = s.size * (0.6f + 0.8f * s.depth);
        m_stars->drawDot(ccp(s.x, s.y), r, starTint(s.tint, a));
        if (s.depth > 0.78f) {
            m_stars->drawDot(ccp(s.x, s.y), r * 3.2f, starTint(s.tint, a * 0.12f));
        }
        if (s.depth > 0.55f) {  // motion streak
            float len = speed * 0.06f;
            float ex = s.x + 0.95f * len, ey = s.y + 0.35f * len;
            if (ex < kW - 8.f && ey < kH - 8.f) {
                m_stars->drawSegment(ccp(s.x, s.y), ccp(ex, ey), r * 0.55f, starTint(s.tint, a * 0.45f));
            }
        }
    }

    // shooting stars
    m_meteorTimer -= dt;
    if (m_meteorTimer <= 0.f && m_meteors.size() < 3) {
        m_meteorTimer = frange(1.4f, 3.2f);
        Meteor m;
        m.x = frange(kW * 0.45f, kW - 22.f);
        m.y = kH - frange(20.f, 60.f);
        float sp = frange(150.f, 230.f);
        m.vx = -sp;
        m.vy = -sp * 0.42f;
        m.life = 0.f;
        m.maxLife = frange(0.55f, 0.9f);
        m_meteors.push_back(m);
    }
    for (size_t i = 0; i < m_meteors.size();) {
        auto& m = m_meteors[i];
        m.life += dt;
        m.x += m.vx * dt;
        m.y += m.vy * dt;
        if (m.life >= m.maxLife) {
            m_meteors.erase(m_meteors.begin() + static_cast<long>(i));
            continue;
        }
        float f = m.life / m.maxLife;
        float fade = std::sin(f * kPi);
        for (int k = 0; k < 9; k++) {
            float tx = m.x - m.vx * 0.012f * k, ty = m.y - m.vy * 0.012f * k;
            float edge = std::min(std::min(tx, kW - tx), std::min(ty, kH - ty));
            float ea = clamp01((edge - 12.f) / 20.f);
            float a = fade * ea * (1.f - k / 9.f);
            if (a > 0.01f) m_stars->drawDot(ccp(tx, ty), 1.9f - k * 0.16f, c4(0.92f, 0.88f, 1.f, a));
        }
        ++i;
    }
}

void CosmicOverlay::drawUi() {
    m_ui->clear();
    m_ui->drawSegment(ccp(26.f, kH - 57.f), ccp(kW - 26.f, kH - 57.f), 0.6f, c4(0.78f, 0.58f, 1.f, 0.35f));

    for (int i = 0; i < cosmic::kFeatureCount; i++) {
        float y = kRowY[i];
        float k = m_knob[i];
        bool pressed = (m_pressRow == i);
        ccColor4F ac = kRows[i].accent;

        // row card (capsule)
        m_ui->drawSegment(ccp(16.f + 17.f, y), ccp(kW - 16.f - 17.f, y), 17.f,
                          c4(0.40f, 0.22f, 0.72f, pressed ? 0.42f : 0.22f));

        // accent beacon
        m_ui->drawDot(ccp(36.f, y), 12.f, c4(ac.r, ac.g, ac.b, 0.08f + 0.20f * k));
        m_ui->drawDot(ccp(36.f, y), 5.2f, c4(ac.r, ac.g, ac.b, 0.50f + 0.50f * k));

        // toggle switch
        float x0 = kToggleX - 12.f, x1 = kToggleX + 12.f;
        if (k > 0.02f) {
            m_ui->drawSegment(ccp(x0, y), ccp(x1, y), 16.f, c4(0.62f, 0.32f, 1.f, 0.16f * k));
        }
        m_ui->drawSegment(ccp(x0, y), ccp(x1, y), 12.f, mix(c4(0.15f, 0.09f, 0.28f), c4(0.52f, 0.24f, 0.96f), k));
        float kx = lerpf(x0, x1, k);
        m_ui->drawDot(ccp(kx, y), 8.6f, mix(c4(0.56f, 0.50f, 0.74f), c4(1.f, 1.f, 1.f), k));
    }
}

void CosmicOverlay::drawHole() {
    m_holeFx->clear();
    m_holeCore->clear();
    m_holeRing->clear();

    float s = m_holeScale;
    float R = kHoleR * s;

    if (s > 0.02f) {
        // gravitational lensing glow
        for (int i = 0; i < 7; i++) {
            m_holeFx->drawDot(ccp(0, 0), R * (3.8f - i * 0.42f), c4(0.50f, 0.20f, 1.f, 0.030f * s));
        }

        // accretion disc: tilted rings of dots with a brighter "hot side"
        float tilt = -0.38f;
        float ca = std::cos(tilt), sa = std::sin(tilt);
        for (int j = 0; j < 4; j++) {
            float rr = R * (1.55f + 0.62f * j);
            float spin = m_time * (5.5f - 1.0f * j);
            constexpr int N = 42;
            ccColor4F inner = c4(1.00f, 0.78f, 0.36f);
            ccColor4F outer = c4(0.66f, 0.30f, 1.00f);
            ccColor4F col = mix(inner, outer, j / 3.f);
            for (int k = 0; k < N; k++) {
                float a = 2.f * kPi * k / N;
                float bright = 0.5f + 0.5f * std::cos(a - spin);
                float x = std::cos(a) * rr, y = std::sin(a) * rr * 0.34f;
                float xr = x * ca - y * sa, yr = x * sa + y * ca;
                float alpha = (0.10f + 0.60f * bright) * s * (1.f - j * 0.14f);
                m_holeFx->drawDot(ccp(xr, yr), (1.1f + 1.3f * bright) * (1.f - j * 0.12f),
                                  c4(col.r, col.g, col.b, alpha));
            }
        }
    }

    // matter spiralling in from the panel
    if (m_swirl >= 0.f && m_swirl < 1.2f) {
        float fade = clamp01(m_swirl / 0.18f) * (1.f - clamp01((m_swirl - 0.95f) / 0.22f));
        constexpr int N = 44;
        for (int i = 0; i < N; i++) {
            float u = std::fmod(m_swirl * 1.15f + static_cast<float>(i) / N, 1.f);  // 0 = far, 1 = at the hole
            float rad = 240.f * std::pow(1.f - u, 1.7f) + kHoleR * 0.5f;
            float ang = i * 2.399963f + u * 9.f + m_swirl * 0.6f;
            CCPoint pt = ccp(std::cos(ang) * rad, std::sin(ang) * rad * 0.9f);
            float a = fade * std::sin(u * kPi) * 0.9f;
            ccColor4F col = mix(c4(0.95f, 0.86f, 1.f), c4(1.f, 0.62f, 0.28f), u);
            m_holeFx->drawDot(pt, 0.9f + 2.3f * u, c4(col.r, col.g, col.b, a));
        }
    }

    // event horizon + photon ring
    if (s > 0.02f) {
        m_holeCore->drawDot(ccp(0, 0), R, c4(0.f, 0.f, 0.f, 1.f));
        ring(m_holeRing, ccp(0, 0), R * 1.05f, 1.6f, c4(1.f, 0.82f, 0.58f, 0.90f * s), 48);
    }

    // shockwave (orb pulse when opening, final flash when the hole implodes)
    if (m_ringT >= 0.f && m_ringT < 1.f) {
        float e = easeOutCubic(m_ringT);
        float a = 1.f - m_ringT;
        ring(m_holeRing, ccp(0, 0), 16.f + 150.f * e, 0.8f + 3.2f * a, c4(0.74f, 0.48f, 1.f, 0.85f * a), 56);
        ring(m_holeRing, ccp(0, 0), 10.f + 95.f * e, 0.6f + 2.0f * a, c4(0.55f, 0.90f, 1.f, 0.6f * a), 48);
    }
}
