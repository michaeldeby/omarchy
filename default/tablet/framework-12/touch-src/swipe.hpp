#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

// Without an explicit binding Hyprland falls back to the focused output.
// On the internal screen, auto-binding is not a request for a different panel.
inline bool onPanel(std::string_view binding, std::string_view panel) {
    return binding.empty() || binding == "[[Auto]]" || binding == "auto" || binding == panel;
}

struct Swipe {
    struct Finger {
        int id = -1;
        double x = 0, y = 0, dx = 0, dy = 0;
        bool lifted = false;
    };
    struct Intent {
        std::string_view action{};
        int progress = 0;
    };
    std::array<Finger, 3> fingers{};
    uint32_t first = 0, release = 0;
    int count = 0, lifted = 0;
    bool blocked = false;

    Finger* find(int id) {
        for (auto& f : fingers)
            if (f.id == id && !f.lifted) return &f;
        return nullptr;
    }
    void down(int id, uint32_t now, double x, double y, bool allowed) {
        if (count && (now - first > 2400 || find(id))) *this = {};
        if (!count) first = now;
        if (count == 3 || lifted || !allowed || now - first > 320) blocked = true;
        // Long two-finger drags are valid. Only reject a late third contact.
        if (count == 2 && std::any_of(fingers.begin(), fingers.begin()+2,
            [](const Finger& f){ return std::hypot(f.dx, f.dy) > 85; })) blocked = true;
        if (count < 3) fingers[count++] = {id, x, y};
    }
    void move(int id, double x, double y) {
        if (auto* f = find(id)) {
            f->dx = x - f->x;
            f->dy = y - f->y;
        }
    }

    Intent intent(uint32_t now) const {
        if (blocked || count != 3 || now - first > 2000 ||
            (lifted && now - release > 460)) return {};
        double x = 0, y = 0;
        for (auto& f : fingers) { x += f.dx; y += f.dy; }
        const bool horizontal = std::abs(x) > std::abs(y);
        const bool closing = !horizontal && y > 0;
        double along = horizontal ? x : y, across = horizontal ? y : x;
        if (std::abs(across) * (closing ? 1.8 : 1.3) > std::abs(along)) return {};

        // Use the middle distance so one late or early finger cannot veto a
        // normal swipe. Closing needs all three fingers and a longer pull.
        std::array<double,3> travel{};
        for (int i=0;i<3;i++) {
            const auto& f = fingers[i];
            travel[i] = (horizontal ? f.dx : f.dy) * (along < 0 ? -1 : 1);
            if (travel[i] < -4) return {};
            if (closing && std::abs(f.dx) > std::max(16., f.dy)) return {};
        }
        std::sort(travel.begin(), travel.end());
        if (travel[1] < 14 || travel[0] < 5) return {};
        int progress = std::min(100, int(100 * travel[1] / (closing ? 112 : 48)));
        if (travel[0] < (closing ? 68 : 12)) progress = std::min(progress, 90);
        return {horizontal ? (x < 0 ? "next" : "previous") : (closing ? "close" : "overview"), progress};
    }
    const char* up(int id, uint32_t now) {
        auto* f = find(id);
        if (!f) return nullptr;
        f->lifted = true;
        if (!lifted) release = now;
        if (++lifted < count) return nullptr;
        const auto result = intent(now);
        *this = {};
        return result.progress == 100 ? result.action.data() : nullptr;
    }
};
