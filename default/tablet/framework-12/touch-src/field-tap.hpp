#pragma once

// A field receives the tap before it can enable its Wayland text input.
// Check after the application has handled touch-up, including a second tap
// in the same field after the user deliberately dismissed the keyboard.
struct FieldTap {
    WP<CWLSurfaceResource> surface;
    wl_event_source* timer = nullptr;
    Vector2D at;
    CBox oldCaret;
    bool hadCaret = false, retried = false;

    void stop() {
        if (timer) { wl_event_source_remove(timer); timer = nullptr; }
        surface.reset();
        hadCaret = retried = false;
    }
    static CTextInput* field(const SP<CWLSurfaceResource>& target) {
        auto& relay = g_pInputManager->m_relay;
        auto input = relay.m_inputMethod ? relay.getFocusedTextInput() : nullptr;
        return input && input->isEnabled() && input->focusedSurface() == target ? input : nullptr;
    }
    static void show() {
        if (IPC::Socket2::sock()) IPC::Socket2::sock()->postEvent({"frameworkterminaltap", "1"});
    }
    void begin(const SP<CWLSurfaceResource>& target, Vector2D global) {
        stop();
        if (!target || !unlocked() || !panelMonitor(Desktop::focusState()->monitor())) return;
        auto win = Desktop::focusState()->window();
        if (!win || win->resource() != target) return;
        surface = target;
        at = global - win->getWindowMainSurfaceBox().pos();
        auto input = field(target);
        if (input && input->hasCursorRectangle()) {
            hadCaret = true;
            oldCaret = input->cursorBox();
        }
    }
    void request(const SP<CWLSurfaceResource>& target) {
        if (!target || !unlocked() || !panelMonitor(Desktop::focusState()->monitor()) ||
            Desktop::focusState()->surface() != target) return stop();
        auto win = Desktop::focusState()->window();
        if (!win || win->resource() != target) return stop();
        if (win->m_ruleApplicator && win->m_ruleApplicator->m_tagKeeper.isTagged("terminal")) {
            show();
            return stop();
        }
        if (surface.lock() != target || timer) return stop();
        timer = wl_event_loop_add_timer(g_pCompositor->m_wlEventLoop, [](void* data) {
            static_cast<FieldTap*>(data)->check();
            return 0;
        }, this);
        if (!timer || wl_event_source_timer_update(timer, 58) < 0) stop();
    }
    void check() {
        auto target = surface.lock();
        auto mon = Desktop::focusState()->monitor();
        if (!target || !unlocked() || !panelMonitor(mon) ||
            Desktop::focusState()->surface() != target || g_pSeatManager->m_state.keyboardFocus.lock() != target ||
            g_pSeatManager->m_seatGrab || g_pInputManager->hasHeldButtons()) return stop();
        auto input = field(target);
        if (!input) {
            if (retried || wl_event_source_timer_update(timer, 115) < 0) return stop();
            retried = true;
            return;
        }
        // Some toolkits keep the previous entry focused on a tap in the
        // margin. An unmoved caret far from the tapped line is not a request.
        if (hadCaret && input->hasCursorRectangle()) {
            const auto rect = input->cursorBox();
            const auto pad = 48 * 1.5 / mon->m_scale;
            if (rect.pos() == oldCaret.pos() && (at.y < rect.y-pad || at.y > rect.y+rect.h+pad)) return stop();
        }
        show();
        stop();
    }
} fieldTap;
