// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: GPL-3.0-or-later

// Inspector — an overlay over the screen showing the view tree, the focus
// chain, the yoga box and the theme values of a view, and the frame's timings.
#pragma once

#include <nanovg.h>

#include <aurore/core/hooks.hpp>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace aurore
{

class View;
class FrameContext;
class InputManager;
struct ControllerState;

/**
 * The built-in inspector, turned on with Application::setInspectorEnabled()
 * (docs/inspector.md). Closed, it only watches for its toggle: F12 on a
 * keyboard, or both sticks pressed in together (L3 + R3) on a controller.
 * Each press goes one step further:
 *
 *  - live: the panel follows the focus, the app keeps every input;
 *  - browse: the inspector takes the controller (and the keys mapped to it)
 *    to walk the tree, the app gets none of it;
 *  - closed again.
 *
 * The rest of this class is what the core calls; an app only needs
 * Application::setInspectorEnabled().
 */
class Inspector
{
  public:
    enum class Mode
    {
        CLOSED,
        LIVE,
        BROWSE,
    };

    /**
     * What an app's panel (Inspector::addPanel) is given to draw with. It
     * draws inside (x, y, width, height) of the inspector's panel, in screen
     * coordinates, with `vg` clipped to it and the default font at 12 points
     * (left, top aligned) already set; the panel's name is drawn above by the
     * inspector.
     */
    struct PanelContext
    {
        NVGcontext* vg = nullptr;
        float x = 0, y = 0, width = 0, height = 0;
        View* selected = nullptr; // the view the inspector shows (follows the focus while live); may be null
        View* focus    = nullptr; // the view that has the focus; may be null
        bool browsing  = false; // browse mode: the controller walks the tree
    };

    struct PanelOptions
    {
        int lines = 4; // the height it asks for, in lines of text (15 points each)
    };

    using Panel = std::function<void(const PanelContext&)>;

    /**
     * Adds a panel of the app's own at the foot of the inspector (a pool's
     * state, a network queue, the app's own view of what is selected), under
     * the details of the selected view. It is drawn only while the inspector
     * is open, in the frame (the render thread, in the time the profiler
     * counts as the inspector's), in the order panels were added, after the
     * Profiler's counters (which have a panel of their own once an app added
     * one). When the screen has no room for all of them the last ones are
     * left out, and the log says so. It must not change the view tree, and a
     * panel that throws is skipped for that frame (a warning the first time).
     * The panel lasts as long as the token (docs/hooks.md); several panels
     * may share a name. Without the inspector open it costs nothing.
     */
    [[nodiscard]] static HookToken addPanel(std::string name, PanelOptions options, Panel draw);

    /// The names of the panels plugged in, in the order they were added.
    static std::vector<std::string> getPanelNames();

    static void setEnabled(bool enabled);
    static bool isEnabled() { return enabled; }

    static void setMode(Mode mode);
    static Mode getMode() { return mode; }
    static bool isOpen() { return mode != Mode::CLOSED; }

    /**
     * Reads the toggle and, when browsing, the controller, whose buttons it
     * then clears from `state` so that the app does not see them.
     */
    static void processInput(InputManager* input, ControllerState* state);

    // In Application::frame(), when open. The timings shown are the
    // Profiler's, which measures while the inspector is open.
    static void beginFrame();
    static void draw(FrameContext* ctx);

    static void forgetView(View* view);

    // Hooks of View, ThemeValues and StyleValues. `recordTarget` is the
    // selected view while the inspector is open (nullptr otherwise), and
    // `recording` is true while that view itself (not its children) draws.
    inline static View* recordTarget = nullptr;
    inline static bool recording     = false;
    static void recordColor(const std::string& name, NVGcolor color);
    static void recordMetric(const std::string& name, float value);

  private:
    inline static bool enabled = false;
    inline static Mode mode    = Mode::CLOSED;
};

} // namespace aurore
