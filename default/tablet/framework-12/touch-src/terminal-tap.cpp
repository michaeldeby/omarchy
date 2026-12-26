#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/managers/SeatManager.hpp>
#include <hyprland/src/managers/SessionLockManager.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/ipc/s2/S2.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/desktop/view/WLSurface.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/ipc/s1/S1.hpp>
#include <hyprland/src/protocols/PrimarySelection.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>
#include <hyprland/src/protocols/core/DataDevice.hpp>
#include <format>
#include <linux/input-event-codes.h>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/view/window/WindowBackend.hpp>
#include <hyprland/src/desktop/view/window/WindowMetadata.hpp>
#include <chrono>
#include <filesystem>
#include "kinetic.hpp"
#include "swipe.hpp"
#include "split-drag.hpp"

namespace {
CHyprSignalListener down, moveTouch, up, cancel, button, touchFocus;
Swipe swipe;
SplitDrag divider;
Vector2D extent;
int orientation = 0;
PHLWINDOWREF closeTarget;
std::string preview;

void showPreview(const std::string& value = {}) {
    if (preview == value) return;
    preview = value;
    if (IPC::Socket2::sock())
        IPC::Socket2::sock()->postEvent({"frameworkprogress", value.empty() ? "clear" : value});
}

std::string targetAddress() {
    auto win = closeTarget.lock();
    auto focus = Desktop::focusState();
    if (!win || !win->mapped() || win != focus->window() || win->resource() != focus->surface()) return {};
    return std::format("{:x}", reinterpret_cast<uintptr_t>(win.get()));
}

bool touchingLayer() {
    auto touch = g_pSeatManager->m_state.touchFocus.lock();
    auto surface = touch ? Desktop::View::CWLSurface::fromResource(touch) : nullptr;
    auto view = surface ? surface->view() : nullptr;
    return view && view->type() == Desktop::View::VIEW_TYPE_LAYER_SURFACE;
}

bool unlocked() {
    return g_pSessionLockManager && !g_pSessionLockManager->isSessionLocked();
}

bool panelMonitor(const PHLMONITOR& monitor) {
    return monitor && monitor->m_name == "eDP-1";
}

bool sameScreen() {
    auto monitor = Desktop::focusState()->monitor();
    return panelMonitor(monitor) && monitor->m_transform == orientation && monitor->m_size == extent;
}

#include "edge-hint.hpp"

// Foot scrolls one cell at a time and stops on touch-up. Let it handle the
// complete drag. Only extend a quick flick on that same focused surface.
struct TerminalScroll {
    Flick flick;
    WP<CWLSurfaceResource> target;
    wl_event_source* timer = nullptr;
    double velocity = 0;
    uint32_t last = 0;
    double scale = 1;

    static uint32_t now() {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }
    bool focused() const {
        auto surface = target.lock();
        const auto& seat = g_pSeatManager->m_state;
        return surface && unlocked() && sameScreen() && !g_pSeatManager->m_seatGrab &&
            !g_pInputManager->hasHeldButtons() &&
            !(g_pInputManager->getModsFromAllKBs() & ~(Input::HL_MODIFIER_CAPS | Input::HL_MODIFIER_MOD2)) &&
            Desktop::focusState()->surface() == surface && seat.keyboardFocus.lock() == surface &&
            seat.pointerFocus.lock() == surface;
    }
    void axis(double delta) {
        g_pSeatManager->sendPointerAxis(now(), WL_POINTER_AXIS_VERTICAL_SCROLL, delta, 0, 0,
            WL_POINTER_AXIS_SOURCE_FINGER, WL_POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL);
        g_pSeatManager->sendPointerFrame();
    }
    void stop() {
        if (timer) {
            wl_event_source_remove(timer);
            timer = nullptr;
            if (focused()) axis(0);
        }
        target.reset();
        flick.reject = true;
    }
    void release(uint32_t t, double dx) {
        if (flick.reject || !flick.started) return;
        velocity = flick.launch(t, dx * scale) / scale;
        if (std::abs(velocity) * scale < .24 || !focused() || target.lock() != g_pSeatManager->m_state.touchFocus.lock()) return;
        auto win = Desktop::focusState()->window();
        if (!win || win->resource() != target.lock() || !win->m_ruleApplicator ||
            !win->m_ruleApplicator->m_tagKeeper.isTagged("terminal")) return;
        std::error_code ec;
        auto exe = std::filesystem::read_symlink(std::format("/proc/{}/exe", win->backend().pid()), ec);
        if (ec || exe != "/usr/bin/foot") return;
        // The Codex TUI consumes raw steps. Regular Foot scrollback applies
        // Omarchy's own 7x wheel multiplier, so keep its coast much shorter.
        if (win->metadata().initialAppID() != "org.omarchy.codex") velocity *= .32;
        last = now();
        timer = wl_event_loop_add_timer(g_pCompositor->m_wlEventLoop, [](void* data) {
            static_cast<TerminalScroll*>(data)->tick();
            return 0;
        }, this);
        if (timer) wl_event_source_timer_update(timer, 16);
    }
    void tick() {
        const auto t = now();
        const auto dt = t - last;
        if (!focused() || dt > 64 || std::abs(velocity) * scale < .13) return stop();
        last = t;
        constexpr double decayMs = 180.;
        const double decay = std::exp(-double(dt) / decayMs);
        axis(velocity * decayMs * (1 - decay));
        velocity *= decay;
        wl_event_source_timer_update(timer, 16);
    }
} scroll;
#include "terminal-edit.hpp"
CHyprSignalListener key, wheel, pointerMove, pen, focusChange, pointerChange;

struct Tap {
    int id = -1;
    unsigned start = 0;
    Vector2D pos;
    WP<CWLSurfaceResource> surface;
} tap;

#include "field-tap.hpp"
void resetSentence() {
    if (IPC::Socket2::sock()) IPC::Socket2::sock()->postEvent({"frameworkcontext", "reset"});
}
// If an app destroys a surface during touch-down, Hyprland may no longer
// announce changes of touch focus. The actual delivery target is still
// updated after each down. Read it on idle without modifying seat state.
wl_event_source* pendingFocus = nullptr;
void forgetFocusCheck() {
    if (pendingFocus) wl_event_source_remove(pendingFocus);
    pendingFocus = nullptr;
}
void captureTouch() {
    if (tap.id < 0 || !tap.surface.expired() || swipe.count != 1 || swipe.blocked || !sameScreen() || !unlocked()) return;
    auto target = g_pSeatManager->m_state.touchFocus.lock();
    if (!target || target != g_pInputManager->m_touchData.touchFocusSurface.lock()) return;
    tap.surface = target;
    if (!TerminalEdit::onLayer(target, "wvkbd")) resetSentence();
    fieldTap.begin(target, tap.pos * extent + Desktop::focusState()->monitor()->m_position);
    if (editCommand) edit.begin(target, tap.id, tap.start, tap.pos);
}
}

APICALL EXPORT std::string PLUGIN_API_VERSION() { return HYPRLAND_API_VERSION; }

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    if (std::string(__hyprland_api_get_hash()) != __hyprland_api_get_client_hash())
        throw std::runtime_error("Rebuild terminal-tap for this Hyprland version");
    auto& input = Event::bus()->m_events.input;
    editCommand = HyprlandAPI::registerHyprCtlCommand(handle, {"frameworkedit", IPC::Socket1::COMMAND_MATCH_PREFIX,
        [](const auto& request) { return edit.action(request); }});
    auto interrupt = [](const auto&, auto&) { scroll.stop(); edit.stop(); fieldTap.stop(); };
    key = input.keyboard.key.listen(interrupt);
    wheel = input.mouse.axis.listen(interrupt);
    pointerMove = input.mouse.move.listen([](const auto& pos, auto& info) {
        if (scroll.timer) scroll.stop();
        if (!info.cancelled && !swipe.count && !edit.visible) edgeHover.motion(pos);
    });
    pen = input.tablet.axis.listen(interrupt);
    focusChange = g_pSeatManager->m_events.keyboardFocusChange.listen([] {
        resetSentence();
        if (scroll.timer) scroll.stop();
        if (!edit.endingDrag) edit.stop();
        fieldTap.stop();
    });
    pointerChange = g_pSeatManager->m_events.pointerFocusChange.listen([] { if (scroll.timer) scroll.stop(); });
    down = input.touch.down.listen([](const auto& e, auto& info) {
        forgetFocusCheck();
        edgeHover.stop();
        fieldTap.stop();
        auto monitor = Desktop::focusState()->monitor();
        const bool braking = scroll.timer && scroll.focused();
        scroll.stop();
        if (!monitor || !unlocked() || info.cancelled) {
            edit.stop();
            showPreview();
            swipe = {};
            tap = {};
            return;
        }
        if (!swipe.count || e.timeMs - swipe.first > 2400 || swipe.find(e.touchID)) {
            showPreview();
            closeTarget.reset();
            divider = {};
            extent = monitor->m_size;
            orientation = monitor->m_transform;
        }
        const auto p = e.pos * extent;
        const auto& margin = monitor->m_reservedArea;
        bool ok = sameScreen() && (!e.device || onPanel(e.device->m_boundOutput, monitor->m_name))
            && p.y > margin.top() && p.y < extent.y - std::max(20., margin.bottom())
            && p.x > 16 && p.x < extent.x - 16;
        swipe.down(e.touchID, e.timeMs, p.x, p.y, ok);
        if (swipe.count != 1 || swipe.blocked || braking) edit.stop();
        if (swipe.count == 2 && !swipe.blocked && !touchingLayer()) divider.start(swipe, monitor);
        if (swipe.count == 3 && divider.active) swipe.blocked = true;
        if (swipe.blocked) showPreview();
        if (swipe.count == 3 && !swipe.blocked) {
            auto win = Desktop::focusState()->window();
            if (win && !touchingLayer()) {
                const auto box = win->getWindowMainSurfaceBox();
                if (std::ranges::all_of(swipe.fingers, [&](const auto& finger) {
                    return box.containsPoint(monitor->m_position + Vector2D{finger.x, finger.y});
                })) closeTarget = win;
            }
        }
        // A three-finger workspace swipe can start on a window row. Invalidate
        // that row's single-touch action as soon as the second finger lands.
        if (swipe.count == 2 && !swipe.blocked && IPC::Socket2::sock())
            IPC::Socket2::sock()->postEvent({"frameworkmultitouch", "1"});
        if (swipe.count == 1 && !swipe.blocked) {
            scroll.scale = monitor->m_scale;
            scroll.flick = {.first = e.timeMs};
        }
        tap = swipe.count == 1 && !braking ? Tap{e.touchID, e.timeMs, e.pos} : Tap{};
        if (tap.id >= 0 && !swipe.blocked)
            pendingFocus = wl_event_loop_add_idle(g_pCompositor->m_wlEventLoop, [](void*) {
                pendingFocus = nullptr;
                captureTouch();
            }, nullptr);
    });
    // A real surface is assigned after down. Edge swipes do not acquire one.
    touchFocus = g_pSeatManager->m_events.touchFocusChange.listen([] {
        forgetFocusCheck();
        captureTouch();
    });
    moveTouch = input.touch.motion.listen([](const auto& e, auto& info) {
        if (info.cancelled) swipe.blocked = true;
        const auto p = e.pos * extent;
        if (info.cancelled || !sameScreen() || !unlocked()) edit.stop();
        else edit.move(e.touchID, e.timeMs, p);
        swipe.move(e.touchID, p.x, p.y);
        if (swipe.count == 2 && unlocked() && sameScreen()) divider.update(swipe, e.timeMs);
        if (swipe.count == 3 && !swipe.blocked) {
            if (!unlocked() || !sameScreen()) swipe.blocked = true;
            const auto intent = swipe.intent(e.timeMs);
            const auto address = intent.action == "close" ? targetAddress() : std::string{};
            if (intent.action.empty() || (intent.action == "close" && address.empty()))
                showPreview();
            else
                showPreview(std::format("{},{},{}", intent.action, intent.progress / 5 * 5, address));
        }
        if (swipe.count == 1 && !swipe.blocked && swipe.find(e.touchID) && !scroll.flick.reject) {
            if (!scroll.flick.started) scroll.target = g_pSeatManager->m_state.touchFocus;
            scroll.flick.sample(e.timeMs, swipe.fingers[0].dy * scroll.scale);
        }
        if (tap.id == e.touchID && (e.pos - tap.pos).size() > 0.015)
            tap.id = -1;
    });
    cancel = input.touch.cancel.listen([](const auto&, auto&) { forgetFocusCheck(); scroll.stop(); edit.stop(); fieldTap.stop(); tap = {}; swipe = {}; showPreview(); });
    up = input.touch.up.listen([](const auto& e, auto& info) {
        if (pendingFocus && !info.cancelled) captureTouch();
        forgetFocusCheck();
        if (info.cancelled) swipe.blocked = true;
        if (info.cancelled) edit.stop();
        else edit.release(e.touchID, e.timeMs);
        if (swipe.count == 2 && unlocked() && sameScreen()) divider.update(swipe, e.timeMs, true);
        if (swipe.count == 1 && !swipe.blocked && swipe.find(e.touchID))
            scroll.release(e.timeMs, swipe.fingers[0].dx);
        if (auto action = swipe.up(e.touchID, e.timeMs); action && unlocked() && sameScreen() && IPC::Socket2::sock()) {
            if (std::string_view(action) == "close") {
                const auto address = targetAddress();
                if (!address.empty() && preview == "close,100," + address)
                    IPC::Socket2::sock()->postEvent({"frameworkswipe", "close," + address});
            } else IPC::Socket2::sock()->postEvent({"frameworkswipe", action});
        }
        if (!swipe.count) showPreview();
        const auto id = std::exchange(tap.id, -1);
        if (info.cancelled || id < 0 || e.touchID != id || e.timeMs - tap.start > 400)
            return;
        auto target = tap.surface.lock();
        if (!target) edit.stop();
        else if (!hintAtEdge(target, tap.pos)) fieldTap.request(target);
        else fieldTap.stop();
    });
    button = input.mouse.button.listen([](const auto& e, auto& info) {
        scroll.stop();
        if (!TerminalEdit::onMenu(g_pSeatManager->m_state.pointerFocus.lock())) edit.stop();
        if (info.cancelled || e.button != BTN_LEFT || !g_pSeatManager) return fieldTap.stop();
        auto target = g_pSeatManager->m_state.pointerFocus.lock();
        if (e.state == WL_POINTER_BUTTON_STATE_PRESSED) {
            if (!TerminalEdit::onLayer(target, "wvkbd")) resetSentence();
            fieldTap.begin(target, g_pInputManager->getMouseCoordsInternal());
        } else fieldTap.request(target);
    });
    std::string output = "none";
    if (g_pInputManager && !g_pInputManager->m_touches.empty() && g_pInputManager->m_touches.front())
        output = g_pInputManager->m_touches.front()->m_boundOutput;
    return {"framework-terminal-tap", "Tablet gestures, touch output: " + output, "michaeldeby", "1.5"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    forgetFocusCheck();
    edgeHover.stop();
    fieldTap.stop();
    edit.stop();
    editCommand.reset();
    scroll.stop();
    key.reset(); wheel.reset(); pointerMove.reset(); pen.reset(); focusChange.reset(); pointerChange.reset();
    down.reset(); moveTouch.reset(); up.reset(); cancel.reset(); button.reset(); touchFocus.reset();
}
