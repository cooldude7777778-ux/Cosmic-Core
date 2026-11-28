#pragma once

// Small helpers shared by the overlay and the drone: easing, colors, procedural shapes.

#include <Geode/Geode.hpp>
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace fx {

    using namespace geode::prelude;

    constexpr float kPi = 3.14159265358979f;

    inline float clamp01(float v) { return std::max(0.f, std::min(1.f, v)); }
    inline float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
    inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
    inline CCPoint lerpP(CCPoint a, CCPoint b, float t) { return ccp(lerpf(a.x, b.x, t), lerpf(a.y, b.y, t)); }

    inline float easeOutCubic(float t) {
        t = 1.f - clamp01(t);
        return 1.f - t * t * t;
    }
    inline float easeOutBack(float t) {
        t = clamp01(t);
        constexpr float c1 = 1.70158f, c3 = c1 + 1.f;
        float u = t - 1.f;
        return 1.f + c3 * u * u * u + c1 * u * u;
    }
    inline float easeInBack(float t) {
        t = clamp01(t);
        constexpr float c1 = 1.70158f, c3 = c1 + 1.f;
        return c3 * t * t * t - c1 * t * t;
    }

    inline float frand() {
        static std::mt19937 rng{0xC05C0u};
        return std::uniform_real_distribution<float>(0.f, 1.f)(rng);
    }
    inline float frange(float a, float b) { return a + (b - a) * frand(); }

    inline ccColor4F c4(float r, float g, float b, float a = 1.f) { return ccc4f(r, g, b, a); }
    inline ccColor4F mix(ccColor4F a, ccColor4F b, float t) {
        return ccc4f(lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t), lerpf(a.a, b.a, t));
    }

    // Additive blending makes glows, sparks and explosions "bloom".
    inline void additive(CCDrawNode* node) {
        ccBlendFunc bf;
        bf.src = GL_SRC_ALPHA;
        bf.dst = GL_ONE;
        node->setBlendFunc(bf);
    }

    inline std::vector<CCPoint> circlePoints(CCPoint c, float r, int n = 40) {
        std::vector<CCPoint> pts;
        pts.reserve(n);
        for (int i = 0; i < n; i++) {
            float a = 2.f * kPi * i / n;
            pts.push_back(ccp(c.x + std::cos(a) * r, c.y + std::sin(a) * r));
        }
        return pts;
    }

    // Hollow ring (transparent fill, colored border).
    inline void ring(CCDrawNode* d, CCPoint c, float r, float width, ccColor4F col, int n = 44) {
        auto pts = circlePoints(c, r, n);
        d->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), ccc4f(0, 0, 0, 0), width, col);
    }

    // Outline of a rounded rectangle (counter-clockwise), origin at bottom-left.
    inline std::vector<CCPoint> roundedRect(float w, float h, float r, int seg = 8) {
        std::vector<CCPoint> v;
        auto corner = [&](float cx, float cy, float a0) {
            for (int i = 0; i <= seg; i++) {
                float a = a0 + (kPi / 2.f) * i / seg;
                v.push_back(ccp(cx + std::cos(a) * r, cy + std::sin(a) * r));
            }
        };
        corner(w - r, h - r, 0.f);
        corner(r, h - r, kPi / 2.f);
        corner(r, r, kPi);
        corner(w - r, r, 3.f * kPi / 2.f);
        return v;
    }

}  // namespace fx
