#pragma once

// Foot turns a long press into a left-button drag at 400ms. Its Wayland
// primary selection survives a second press even after the highlight goes.
// Keep only weak references. No selection text crosses the compositor IPC.
struct TerminalEdit {
    enum class Phase { Prepare, Hold, Release, Selected, Expire };
    Phase phase = Phase::Prepare;
    WP<CWLSurfaceResource> surface;
    WP<IDataSource> primary, pasteOffer;
    // Foot keeps its last primary selection until it is replaced. Only
    // show Copy near that range when a later hold is in the same window.
    WP<IDataSource> lastDrag;
    Vector2D dragStart, dragEnd;
    int id = -1;
    uint32_t first = 0, token = TerminalScroll::now();
    Vector2D start, point;
    bool shifted = false, dragged = false, visible = false, browser = false, endingDrag = false;
    wl_event_source* timer = nullptr;

    static bool onLayer(const SP<CWLSurfaceResource>& resource, std::string_view name) {
        auto s = resource ? Desktop::View::CWLSurface::fromResource(resource) : nullptr;
        auto view = s ? s->view() : nullptr;
        if (!view || view->type() != Desktop::View::VIEW_TYPE_LAYER_SURFACE) return false;
        auto layer = Desktop::View::CLayerSurface::fromView(view);
        return layer && layer->m_namespace == name;
    }
    static bool onMenu(const SP<CWLSurfaceResource>& resource) {
        return onLayer(resource, "framework-edit");
    }
    static void leaveKeyboard() {
        // A stationary pointer can still hover the on-screen keyboard as
        // a finger selects text. Hyprland drops PRIMARY if the pointer
        // client has no selection device. Leave just that stale hover.
        if (onLayer(g_pSeatManager->m_state.pointerFocus.lock(), "wvkbd") &&
            !(PROTO::data && PROTO::data->dndActive()) && !g_pInputManager->hasHeldButtons())
            g_pSeatManager->setPointerFocus(nullptr, {});
    }
    bool focused() const {
        auto s = surface.lock();
        auto win = Desktop::focusState()->window();
        return s && win && win->mapped() && win->resource() == s &&
            Desktop::focusState()->surface() == s && g_pSeatManager->m_state.keyboardFocus.lock() == s &&
            unlocked() && sameScreen() && !g_pSeatManager->m_seatGrab &&
            !g_pInputManager->hasHeldButtons() &&
            !(g_pInputManager->getModsFromAllKBs() & ~(Input::HL_MODIFIER_CAPS | Input::HL_MODIFIER_MOD2));
    }
    SP<IDataSource> ownSelection() const {
        auto s = surface.lock();
        auto selection = g_pSeatManager->m_selection.currentPrimarySelection.lock();
        auto source = dynamic_cast<CPrimarySelectionSource*>(selection.get());
        auto device = source ? source->m_device.lock() : nullptr;
        return s && device && device->client() == s->client() ? selection : nullptr;
    }
    bool nearSelection() const {
        if (lastDrag.expired() || primary.lock() != lastDrag.lock()) return true;
        const double padding = 22 * 1.5 / Desktop::focusState()->monitor()->m_scale;
        if (point.y < std::min(dragStart.y,dragEnd.y)-padding ||
            point.y > std::max(dragStart.y,dragEnd.y)+padding) return false;
        if (std::abs(dragStart.y-dragEnd.y) > 12) return true;
        return point.x >= std::min(dragStart.x,dragEnd.x)-padding &&
               point.x <= std::max(dragStart.x,dragEnd.x)+padding;
    }
    static bool canPaste() {
        auto data = g_pSeatManager->m_selection.currentSelection.lock();
        return data && std::ranges::any_of(data->mimes(), [](const auto& mime) {
            return mime.starts_with("text/plain") || mime == "UTF8_STRING" || mime == "STRING";
        });
    }
    // Foot's standard selection override lets a finger select text over
    // mouse-reporting TUIs. Change only this client's Wayland modifiers,
    // never physical keyboard state or a compositor binding.
    void overrideMouse(bool on) {
        if (shifted == on) return;
        shifted = on;
        auto s = surface.lock();
        if (!s || s != g_pSeatManager->m_state.keyboardFocus.lock()) return;
        auto kb = g_pSeatManager->m_keyboard.lock();
        auto mods = kb ? kb->m_modifiersState : decltype(kb->m_modifiersState){};
        if (on) mods.depressed |= uint32_t(Input::HL_MODIFIER_SHIFT);
        g_pSeatManager->sendKeyboardMods(mods.depressed, mods.latched, mods.locked, mods.group);
    }
    void schedule(Phase next, int delay) {
        phase = next;
        if (!timer) timer = wl_event_loop_add_timer(g_pCompositor->m_wlEventLoop, [](void* data) {
            static_cast<TerminalEdit*>(data)->tick();
            return 0;
        }, this);
        if (!timer || wl_event_source_timer_update(timer, delay) < 0) stop();
    }
    void hide() {
        if (visible && IPC::Socket2::sock()) IPC::Socket2::sock()->postEvent({"frameworkedit", "hide"});
        visible = false;
    }
    void stop() {
        if (timer) { wl_event_source_remove(timer); timer = nullptr; }
        overrideMouse(false);
        hide();
        surface.reset();
        primary.reset();
        pasteOffer.reset();
        id = -1;
        dragged = browser = false;
    }
    void begin(const SP<CWLSurfaceResource>& touch, int finger, uint32_t time, Vector2D pos) {
        if (visible && onMenu(touch)) return;
        stop();
        if (!touch || finger < 0 || !unlocked() || !sameScreen()) return;
        auto win = Desktop::focusState()->window();
        if (!win || win->resource() != touch || !win->m_ruleApplicator) return;
        const auto& tags = win->m_ruleApplicator->m_tagKeeper;
        const bool terminal = tags.isTagged("terminal");
        if (!terminal && !tags.isTagged("chromium-based-browser") &&
            !win->metadata().initialAppID().starts_with("chrome-")) return;
        surface = touch;
        if (!focused()) return stop();
        if (terminal) {
            std::error_code ec;
            auto exe = std::filesystem::read_symlink(std::format("/proc/{}/exe", win->backend().pid()), ec);
            if (ec || exe != "/usr/bin/foot") return stop();
        }
        leaveKeyboard();
        if (!terminal) {
            // Keep Chromium's native text controls. Intervene only if a
            // stationary hold on a selection starts a new Wayland drag.
            if (!PROTO::data || PROTO::data->dndActive()) return stop();
            primary = ownSelection();
            if (primary.expired()) return stop();
            browser = true;
        }
        id = finger;
        first = time;
        start = point = pos * extent;
        if (!browser) schedule(Phase::Prepare, 310);
    }
    void tick() {
        if (phase == Phase::Expire || !focused() || !IPC::Socket2::sock()) return stop();
        if (id >= 0 && g_pSeatManager->m_state.touchFocus.lock() != surface.lock()) return stop();
        if (phase == Phase::Release) {
            // Let Foot receive the complete touch-up and frame first. A
            // modifier change in front of touch-up would click the TUI.
            overrideMouse(false);
            if (dragged || !visible) return schedule(Phase::Selected, 45);
            return schedule(Phase::Expire, 7000);
        }
        if (phase == Phase::Prepare) {
            overrideMouse(true);
            return schedule(Phase::Hold, 150);
        }
        if (browser && (primary.expired() || primary.lock() != ownSelection())) return stop();
        primary = ownSelection();
        if (dragged && !primary.expired()) {
            lastDrag = primary;
            dragStart = start;
            dragEnd = point;
        } else if (!browser && !nearSelection()) primary.reset();
        pasteOffer.reset();
        if (!browser && canPaste()) pasteOffer = g_pSeatManager->m_selection.currentSelection;
        const bool copy = !primary.expired(), paste = !pasteOffer.expired();
        if (dragged && !copy) return stop();
        if (!copy && !paste) {
            if (id >= 0) return schedule(Phase::Expire, 12000);
            return stop();
        }
        const auto& margin = Desktop::focusState()->monitor()->m_reservedArea;
        visible = true;
        IPC::Socket2::sock()->postEvent({"frameworkedit", std::format("{},{:.0f},{:.0f},{:.0f},{:.0f},{},{}",
            ++token, point.x, point.y, margin.top(), extent.y-margin.bottom(), int(copy), int(paste))});
        schedule(Phase::Expire, id >= 0 ? 12000 : 7000);
    }
    void move(int finger, uint32_t time, Vector2D p) {
        if (finger != id || id < 0) return;
        if ((p-start).size() * Desktop::focusState()->monitor()->m_scale <= 16 && !dragged) return;
        if (browser) {
            // Touch-driven refocus can leave a drag pointed at the parked
            // mouse (e.g. on the keyboard). On genuine motion inside the
            // source window, address the drag to that window. During DnD
            // setPointerFocus updates only the drop target, not the mouse.
            if (PROTO::data && PROTO::data->dndActive() && focused() &&
                g_pSeatManager->m_state.touchFocus.lock() == surface.lock() &&
                Desktop::focusState()->window()->getWindowMainSurfaceBox().containsPoint(
                    p + Desktop::focusState()->monitor()->m_position))
                g_pSeatManager->setPointerFocus(surface.lock(), {});
            return stop();
        }
        if (time-first < 390 || !focused()) return stop();
        if (!dragged) {
            hide();
            dragged = true;
            schedule(Phase::Expire, 18000);
        }
        point = p;
    }
    void release(int finger, uint32_t time) {
        if (finger != id || id < 0) return;
        id = -1;
        if (browser) {
            if (time-first < 290 || !focused() || !PROTO::data || !PROTO::data->dndActive() ||
                primary.expired() || primary.lock() != ownSelection()) return stop();
            // The compositor otherwise drops at the centre of the surface
            // until the first touch motion, potentially into another field.
            // Hyprland briefly clears and restores keyboard focus inside this call.
            endingDrag = true;
            PROTO::data->abortDndIfPresent();
            endingDrag = false;
            if (!browser || !focused()) return stop();
            schedule(Phase::Selected, 90);
            return;
        }
        if (time-first <= 400 || !focused()) return stop();
        if (dragged) leaveKeyboard();
        schedule(Phase::Release, 16);
    }
    IPC::Socket1::SResponse action(const IPC::Socket1::SRequest& req) {
        if (!visible || id >= 0 || !focused()) return "inactive";
        const auto suffix = std::format(" {}",token);
        if (!browser && req.command == "frameworkedit paste" + suffix && !pasteOffer.expired() &&
            pasteOffer.lock() == g_pSeatManager->m_selection.currentSelection.lock() && canPaste()) {
            stop();
            const auto time = TerminalScroll::now();
            g_pSeatManager->sendKeyboardKey(time, KEY_PASTE, WL_KEYBOARD_KEY_STATE_PRESSED);
            g_pSeatManager->sendKeyboardKey(time, KEY_PASTE, WL_KEYBOARD_KEY_STATE_RELEASED);
            return "pasted";
        }
        if (!primary.expired() && primary.lock() == ownSelection()) {
            if (req.command == "frameworkedit check" + suffix) return "selected";
            if (req.command == "frameworkedit copy" + suffix) { stop(); return "selected"; }
        }
        return "inactive";
    }
} edit;
SP<IPC::Socket1::SCommand> editCommand;
