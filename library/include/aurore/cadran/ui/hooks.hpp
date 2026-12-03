// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: GPL-3.0-or-later

// ui::hooks — what Cadran asks of the app above it (the main screen, the
// tabs, its identity, saving the preferences) without knowing it: the app
// fills this in once at start-up, before any screen opens. Each hook left
// empty does nothing (or answers nothing).
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>
#include <aurore.hpp>

#include <aurore/cadran/ui/cadran_frame.hpp>

namespace ui::hooks
{

/// What Cadran asks of the app, filled in once at start-up (get()). Each hook
/// left empty does nothing.
/// A line an app adds to the − menu (ui::quick_settings), after Aurore's.
struct QuickLine
{
    std::string label; ///< "Seasonal decor · On": the setting and its value
    std::string icon; ///< a CadranIcon's name, as on the app's Preferences line
    /// A on the line: makes the change (or opens its picker), then calls
    /// `after` once it is made (the screen shown is read again).
    std::function<void(std::function<void()> after)> open;
};

struct Hooks
{
    /// The main screen.
    std::function<bool(aurore::Activity* activity)> is_main; ///< `activity` is it
    std::function<void(aurore::Activity* main, int position, const std::string& row)> open_tab;
    std::function<void(aurore::Activity* main)> update_title;
    /// A new main screen, pushed, on tab `position`, the focus on `row`.
    std::function<void(int position, const std::string& row)> push_main;

    /// The tabs: re-read the one shown, the name of the screen shown and of
    /// the main screen's tab ("tab/about"), and whether a view is a tab.
    std::function<void()> refresh_shown;
    std::function<std::string()> shown_screen;
    std::function<std::string()> main_screen;
    std::function<bool(aurore::View* view)> is_tab;
    /// A tab (CadranTab) has come on screen, `screen` its name ("tab/about"):
    /// for an app's frame statistics. Unset: nothing.
    std::function<void(const std::string& screen)> tab_shown;
    /// Whether the app is in the foreground (a console's applet focus); a
    /// tab's timer refreshes only then. Unset: always.
    std::function<bool()> in_focus;

    /// The sidebar position of the tab whose screen name is `screen`, -1 when
    /// there is none; and the position to fall back on.
    std::function<int(const std::string& screen)> tab_position;
    std::function<int()> settings_tab;
    /// The rail's icons (cadran/view/cadran_icon), one per sidebar position,
    /// "" for a separator.
    std::function<std::vector<std::string>()> rail_icons;

    /// The app: its version and commit (the header's badge), whether it is a
    /// release, and whether it writes nothing for now (a read-only mode: the
    /// header's pill says so).
    std::function<std::string()> version;
    std::function<std::string()> commit;
    std::function<bool()> is_release;
    std::function<bool()> read_only;
    /// The app's logo, drawn in a `w` × `h` box at (0, 0) (CadranIcon "mark":
    /// the header's, the about screen's). Unset: Aurore's.
    std::function<void(NVGcontext* vg, float w, float h)> mark;
    /// A mode of the app the main screen's pill says over every screen: fills
    /// `mode` in and returns true while it lasts (parental controls paused,
    /// unlocked…). Unset or false: the screen's own words, or read-only.
    std::function<bool(cadran::PillMode& mode)> pill;
    /// The icons of the lines of the app's own screens that Cadran dresses
    /// (a DetailCell's id, a CadranIcon's name), besides Aurore's.
    std::function<std::vector<std::pair<const char*, const char*>>()> screen_icons;
    /// The title of the main screen's tab `screen` ("tab/about"), for the
    /// crumb of a screen opened from it. Unset: none.
    std::function<std::string(const std::string& screen)> tab_title;
    /// Whether `frame` (a screen's root view) is a screen of its own, not a
    /// step from the one under it: a child's screen, a lock screen. It gets
    /// no crumb and no version badge (cadran::is_standalone_screen). Unset:
    /// the screens holding a view with the id "cadran/standalone".
    std::function<bool(aurore::View* frame)> standalone_screen;
    /// Today, "2026-10-08", by the app's own clock (the console's user clock).
    /// Unset: the system's local date.
    std::function<std::string()> today;

    /// The folder of the user's own theme files (*.theme, docs/themes.md),
    /// listed by the theme picker after Aurore's presets: the app's, such as
    /// "sdmc:/config/<app>/themes". Unset: the presets only.
    std::function<std::string()> themes_dir;

    /// Saves ui::prefs() (the language, theme, text size and effects chosen):
    /// false when it cannot be saved at all. Unset: the choice lasts until the
    /// app quits.
    std::function<bool()> save_prefs;
    /// More lines for the − menu (ui::quick_settings), after the language,
    /// theme, text size and density: an app's or its library's own settings
    /// of the look. Unset: those four only.
    std::function<std::vector<QuickLine>()> quick_lines;
    /// Send a report, offered by a failure's dialog. Unset: not offered.
    std::function<void()> send_report;

    /// The dialog around a content box: every dialog Cadran makes
    /// (ui::confirm, ui::dialog, ui::info, the steppers...) is built through it,
    /// so an app can answer its own aurore::Dialog subclass (another card,
    /// another open and close). The dialog takes `content` as aurore::Dialog's
    /// constructor does, and Cadran dresses and fills it as usual
    /// (cadran::style_dialog, the buttons). Unset, or a null answer: Aurore's
    /// aurore::Dialog. Main thread.
    std::function<aurore::Dialog*(aurore::Box* content)> dialog_factory;

    /// A flag of the app's environment, for its tests (`name`: "STILL_FOCUS",
    /// "CADRAN_NOGLOW", "FOCUS_LOG", "CUT_TEXT", "DOCKED", "BATTERY"). Unset:
    /// the process environment's AURORE_<name> ("1", "true" or "yes"), in a
    /// build with AURORE_DEV_TOOLS (not a release one, by default), never on
    /// the console.
    std::function<bool(const char* name)> env_flag;
};

/// The one set, filled in at start-up.
Hooks& get();

} // namespace ui::hooks
