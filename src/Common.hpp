#pragma once

#include <Geode/Geode.hpp>
#include <string_view>

namespace cosmic {

    // Feature toggles. Index order matches the rows in the GUI.
    struct Flags {
        bool hitboxes = false;  // 0: Show Hitboxes
        bool suicide  = false;  // 1: Suicide
        bool drone    = false;  // 2: Drone Death
        bool freeze   = false;  // runtime only: gameplay is frozen while the drone flies in
    };

    inline Flags& flags() {
        static Flags f;
        return f;
    }

    inline constexpr int kFeatureCount = 3;
    inline constexpr char const* kKeys[kFeatureCount] = {"hitboxes", "suicide", "drone"};

    inline bool getFlag(int i) {
        auto& f = flags();
        return i == 0 ? f.hitboxes : (i == 1 ? f.suicide : f.drone);
    }

    // Implemented in main.cpp
    void loadFlags();
    void setFlag(int i, bool value);
    void playSfx(std::string_view file, float volume = 1.f);

}  // namespace cosmic
