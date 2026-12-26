#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Use panel pixels for velocity thresholds, logical pixels for Wayland motion.
struct Flick {
    uint32_t first = 0, last = 0;
    double y = 0, velocity = 0;
    bool started = false, reject = false;
    void sample(uint32_t now, double dy) {
        if (reject) return;
        if (!started) {
            if (now - first >= 300) reject = true; // long press / text selection
            if (std::abs(dy) < 10 || reject) return;
            started = true;
        } else if (const auto dt = now - last; dt > 0) {
            const double speed = (dy - y) / dt;
            // A pause or reversal must not carry the old momentum forward.
            if (dt > 75 || velocity * speed < 0) velocity = 0;
            if (dt <= 75) velocity += (speed - velocity) * (1 - std::exp(-double(dt) / 32.));
        } else return;
        last = now;
        y = dy;
    }
    double launch(uint32_t now, double dx) const {
        if (reject || !started || now - last > 52 || std::abs(y) < 60 ||
            std::abs(dx) > std::abs(y) * .45 || y * velocity <= 0) return 0;
        const double v = std::clamp(std::abs(velocity) - .72, 0., 3.2);
        return std::copysign(v, -velocity);
    }
};
