#pragma once
#include <hyprland/src/desktop/state/ViewState.hpp>

// Start only across a shared tiled edge. Within one app, leave two fingers
// to the app (including zoom, selection and drawing).
struct SplitDrag {
    PHLWINDOWREF leading, trailing;
    bool horizontal = false, active = false;
    int lower = 0, upper = 0, sent = 0;
    uint32_t last = 0;

    void start(const Swipe& swipe, const PHLMONITOR& monitor) {
        const auto& a = swipe.fingers[0];
        const auto& b = swipe.fingers[1];
        if (std::hypot(a.x-b.x,a.y-b.y) > 195) return;
        auto at = [&](const auto& f) {
            return Desktop::viewState()->hitTest().windowAt(
                monitor->m_position + Vector2D{f.x,f.y}, Desktop::View::ALLOW_FLOATING);
        };
        auto one = at(a), two = at(b);
        if (!one || !two || one == two || one->isFloating() || two->isFloating() ||
            one->m_workspace != monitor->m_activeWorkspace || one->m_workspace != two->m_workspace) return;
        auto first = one->getWindowMainSurfaceBox(), second = two->getWindowMainSurfaceBox();
        horizontal = std::min(first.y+first.h,second.y+second.h) - std::max(first.y,second.y) > 36;
        if (!horizontal && std::min(first.x+first.w,second.x+second.w) - std::max(first.x,second.x) <= 36) return;
        if (horizontal ? first.x > second.x : first.y > second.y) {
            std::swap(one,two);
            std::swap(first,second);
        }
        const double gap = horizontal ? second.x-first.x-first.w : second.y-first.y-first.h;
        if (gap < -2 || gap > 72) return;
        leading = one;
        trailing = two;
        lower = -std::max(0, int(horizontal ? first.w-180 : first.h-125));
        upper = std::max(0, int(horizontal ? second.w-180 : second.h-125));
    }
    void update(const Swipe& swipe, uint32_t now, bool final = false) {
        if (swipe.count != 2 || swipe.lifted || swipe.blocked || now - swipe.first < 110 ||
            (!final && active && now-last < 16)) return;
        auto one = leading.lock(), two = trailing.lock();
        if (!one || !two || !one->mapped() || !two->mapped() || one->isFloating() || two->isFloating() ||
            one->m_workspace != two->m_workspace || one->m_workspace != Desktop::focusState()->monitor()->m_activeWorkspace)
            return;
        const auto& a = swipe.fingers[0];
        const auto& b = swipe.fingers[1];
        double d1 = horizontal ? a.dx : a.dy, d2 = horizontal ? b.dx : b.dy;
        const double drift = horizontal ? a.dy+b.dy : a.dx+b.dx;
        if (!active && (d1*d2 <= 0 || std::min(std::abs(d1),std::abs(d2)) < 10 ||
                        std::abs(d1+d2) < std::abs(drift)*1.3)) return;
        if (std::abs(d1-d2) > 68) return;
        const int distance = std::clamp(int(std::round((d1+d2)/2)),lower,upper);
        const int delta = distance - sent;
        if (!delta || !IPC::Socket2::sock()) return;
        IPC::Socket2::sock()->postEvent({"frameworkresize", std::format("{:x},{},{}",
            reinterpret_cast<uintptr_t>(one.get()), horizontal ? delta : 0, horizontal ? 0 : delta)});
        last = now;
        sent = distance;
        active = true;
    }
};
