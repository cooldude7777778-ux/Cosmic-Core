#pragma once

#include "Common.hpp"
#include <vector>

using namespace geode::prelude;

// A persistent overlay that lives above every scene:
//  - a draggable glowing orb (visible everywhere except inside levels / the editor)
//  - a galactic GUI that blooms open from the orb and gets swallowed by a black hole on close
class CosmicOverlay : public CCLayer {
public:
    static CosmicOverlay* create();

protected:
    enum class State { Closed, Opening, Open, Closing };

    struct Star {
        float x, y, depth, phase, size;
        int tint;
    };
    struct Meteor {
        float x, y, vx, vy, life, maxLife;
    };

    bool init() override;
    void update(float dt) override;
    void onEnter() override;  // called every time the overlay is attached to a new scene

    bool ccTouchBegan(CCTouch* touch, CCEvent* event) override;
    void ccTouchMoved(CCTouch* touch, CCEvent* event) override;
    void ccTouchEnded(CCTouch* touch, CCEvent* event) override;
    void ccTouchCancelled(CCTouch* touch, CCEvent* event) override;

    // construction
    void buildButton();
    void buildPanel();
    void buildHole();

    // state machine
    void toggleGui();
    void openGui();
    void closeGui();
    void snapClosed();
    void animateOpen(float u);
    void animateClose(float t);
    void onRowTapped(int row);
    int rowAt(CCPoint worldPos);

    // per-frame drawing
    void updateStars(float dt);
    void drawUi();
    void drawHole();

    CCPoint center() const;

    // --- state
    State m_state = State::Closed;
    float m_t = 0.f;       // time inside the current animation
    float m_time = 0.f;    // global animation clock
    CCSize m_win;

    bool m_inLevel = false;
    float m_showT = 1.f;   // orb show/hide animation (0 = hidden, 1 = shown)
    float m_pressScale = 1.f;

    CCPoint m_home;        // where the user parked the orb
    CCPoint m_btnPos;      // current (smoothed) orb position
    CCPoint m_btnTarget;
    CCPoint m_panelStart;

    // touch
    bool m_touchOnBtn = false;
    bool m_dragged = false;
    int m_pressRow = -1;
    CCPoint m_touchStart;
    CCPoint m_grabOffset;

    // black hole / fx parameters
    float m_holeScale = 0.f;
    float m_ringT = -1.f;
    float m_swirl = -1.f;

    float m_knob[cosmic::kFeatureCount] = {};

    // star field
    std::vector<Star> m_starData;
    std::vector<Meteor> m_meteors;
    float m_meteorTimer = 1.2f;

    // nodes
    CCLayerColor* m_dim = nullptr;
    CCNode* m_btn = nullptr;
    CCDrawNode* m_btnGlow = nullptr;
    CCDrawNode* m_btnSpin = nullptr;
    CCDrawNode* m_btnOrbit = nullptr;
    CCNode* m_panel = nullptr;
    CCDrawNode* m_stars = nullptr;
    CCDrawNode* m_ui = nullptr;
    CCLabelBMFont* m_title = nullptr;
    CCLabelBMFont* m_rowLabels[cosmic::kFeatureCount] = {};
    CCNode* m_hole = nullptr;
    CCDrawNode* m_holeFx = nullptr;
    CCDrawNode* m_holeCore = nullptr;
    CCDrawNode* m_holeRing = nullptr;
};
