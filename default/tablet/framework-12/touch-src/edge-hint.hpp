#pragma once
#include <hyprland/src/desktop/state/ViewState.hpp>

// A slightly off-centre tap still belongs to the app (e.g. a scrollbar).
// Reveal a wider target for the *next* drag only at a shared tiled edge.
bool hintAtEdge(const SP<CWLSurfaceResource>& surface, Vector2D pos, bool hover = false) {
    auto mon = Desktop::focusState()->monitor();
    if (!surface || !panelMonitor(mon) || (!hover && !sameScreen()) || !unlocked() || !IPC::Socket2::sock()) return false;
    const auto p = hover ? pos : pos * mon->m_size + mon->m_position;
    auto win = hover ? Desktop::viewState()->hitTest().windowAt(p, Desktop::View::ALLOW_FLOATING) :
                       Desktop::focusState()->window();
    if (!win || surface != win->resource() || win->isFloating() || win->m_workspace != mon->m_activeWorkspace) return false;
    const auto box = win->getWindowMainSurfaceBox();
    const double scale = 1.5 / mon->m_scale;
    if (!box.containsPoint(p)) return false;
    for (bool vertical : {true,false}) {
        const double a = vertical ? box.x : box.y, b = a + (vertical ? box.w : box.h);
        const double at = vertical ? p.x : p.y;
        const bool first = b-at < at-a;
        if (std::min(at-a,b-at) > (hover ? 16 : 24)*scale) continue;
        const double beyond = first ? b+48*scale : a-48*scale;
        auto other = Desktop::viewState()->hitTest().windowAt(
            vertical ? Vector2D{beyond,p.y} : Vector2D{p.x,beyond}, Desktop::View::ALLOW_FLOATING);
        if (!other || other == win || other->isFloating() || other->m_workspace != win->m_workspace) continue;
        auto leading = first ? win : other;
        auto trailing = first ? other : win;
        const auto left = leading->getWindowMainSurfaceBox(), right = trailing->getWindowMainSurfaceBox();
        const double centre = vertical ? (left.x+left.w+right.x)/2 : (left.y+left.h+right.y)/2;
        if (std::abs(at-centre) > (hover ? 22 : 29)*scale) continue;
        const double start = vertical ? std::max(left.y,right.y) : std::max(left.x,right.x);
        const double end = vertical ? std::min(left.y+left.h,right.y+right.h) : std::min(left.x+left.w,right.x+right.w);
        const double along = vertical ? p.y : p.x;
        if (end-start < 92*scale || along < start || along > end) continue;
        IPC::Socket2::sock()->postEvent({"frameworkedge", std::format("{:x},{},{:.0f},{}",
            reinterpret_cast<uintptr_t>(leading.get()), vertical ? 0 : 1,
            along - (vertical ? mon->m_position.y : mon->m_position.x), hover ? "hover" : "tap")});
        return true;
    }
    return false;
}

// Do the hit test once when motion settles. Do not poll, change the mouse
// focus or take input from the app just to preview a nearby split.
struct EdgeHover {
    wl_event_source* timer = nullptr;
    Vector2D last = {-1,-1};
    bool hinted = false;
    void stop() {
        if (timer) { wl_event_source_remove(timer); timer = nullptr; }
        hinted = false;
    }
    void motion(const Vector2D& pos) {
        if (pos == last) return;
        last = pos;
        if (!timer) timer = wl_event_loop_add_timer(g_pCompositor->m_wlEventLoop, [](void* data) {
            static_cast<EdgeHover*>(data)->settled();
            return 0;
        }, this);
        if (timer && wl_event_source_timer_update(timer, 105) < 0) stop();
    }
    void settled() {
        if (!unlocked() || !IPC::Socket2::sock() || g_pInputManager->m_lastInputTouch ||
            g_pInputManager->hasHeldButtons() || g_pSeatManager->m_seatGrab ||
            (PROTO::data && PROTO::data->dndActive())) return;
        const bool near = hintAtEdge(g_pSeatManager->m_state.pointerFocus.lock(), last, true);
        if (hinted && !near) IPC::Socket2::sock()->postEvent({"frameworkedge", "leave"});
        hinted = near;
    }
} edgeHover;
