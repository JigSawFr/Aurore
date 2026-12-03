// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: GPL-3.0-or-later

// ui::prefs — what the user chose for Cadran's look: the language, the
// theme, the text size, the effects and the sidebar. The app keeps them in its own
// settings and hands them over with use_prefs() at start-up, before the
// first screen; the pickers (ui::pick_language…) change them there, then
// save them through ui::hooks::get().save_prefs.
#pragma once

#include <map>
#include <string>

namespace ui
{

/// The version of the format of Prefs::extra (a key/value map the app keeps
/// with the rest of its preferences). A key added keeps it; a key whose
/// meaning changes raises it.
constexpr int EXTRA_SCHEMA = 1;

/// What the user chose for Cadran's look. The app keeps it in its settings
/// and hands it over with use_prefs().
struct Prefs
{
    std::string language = "system"; ///< "system" or one of LANGUAGES
    std::string theme    = "dark"; ///< one of THEMES: the light or dark variant
    /// A theme file over the boards' palettes (aurore::Theme::loadFile: a
    /// preset "builtin:<id>" or a file of the app's themes folder,
    /// ui::hooks' themes_dir); "" for the boards' own. A file that styles one
    /// variant only takes it, whatever `theme` says.
    std::string theme_file;
    std::string text_size = "auto"; ///< one of TEXT_SIZES: "auto", larger on a TV
    std::string effects   = "auto"; ///< one of EFFECTS: "auto", lighter on battery
    /// One of DENSITIES: how close the screens' pieces stand (the text keeps
    /// its size). "auto": dense on a compact screen, the app's own elsewhere.
    std::string density = "auto";
    bool glow           = true; ///< the Cadran screens' background glow
    /// The main screen's sidebar: "auto" (on its icons while a tab has the
    /// focus, open over the tab while the focus is on it), "open" (always)
    /// or "icons" (always on its icons). cadran::apply_rail() after a change.
    std::string rail = "auto";
    /// The app's own settings of the look (a seasonal decor, a header mark's
    /// style…), by name, as text: Cadran knows none of them and keeps them as
    /// they are. The app writes `extra` and `extra_schema` with its other
    /// preferences, and reads them back with load_extra(). A key is 1 to 64
    /// characters of a-z, 0-9, '_', '.', '-' and '/', a value up to 4096 bytes.
    std::map<std::string, std::string> extra;
    /// The format of `extra`: EXTRA_SCHEMA, to be written along with it.
    int extra_schema = EXTRA_SCHEMA;
    /// Set by load_extra() when the file came from a newer version: `extra` is
    /// then empty and set_extra() changes nothing, so that the app does not
    /// write over what it could not read.
    bool extra_locked = false;
};

constexpr const char* LANGUAGES[]  = { "system", "en-US", "fr", "fr-CA", "de", "es", "es-419", "it", "nl",
     "pt", "pt-BR", "ru", "ja", "ko", "zh-Hans", "zh-Hant" };
constexpr const char* THEMES[]     = { "system", "light", "dark" };
constexpr const char* TEXT_SIZES[] = { "auto", "normal", "large", "largest" };
constexpr const char* EFFECTS[]    = { "auto", "full", "reduced" };
constexpr const char* RAILS[]      = { "auto", "open", "icons" };
constexpr const char* DENSITIES[]  = { "auto", "comfortable", "compact", "dense" };

/// The ones in use: the app's (use_prefs), else defaults of their own.
Prefs& prefs();
/// From now on, prefs() is `p`, which must outlive every screen.
void use_prefs(Prefs& p);

/// What the app read for `extra`: `schema` is the number saved with it (0 when
/// the file has none), `values` what was saved. A schema it knows (EXTRA_SCHEMA
/// or older) sets prefs().extra to `values`, every key kept, those it does not
/// know too. No schema (an older file) leaves `extra` empty. A newer schema
/// leaves it empty and locks it (Prefs::extra_locked): the app must then not
/// write `extra` back over the file. True unless locked.
bool load_extra(int schema, std::map<std::string, std::string> values);
/// prefs().extra[key], `fallback` when there is none.
std::string extra_value(const std::string& key, const std::string& fallback = "");
/// Sets prefs().extra[key] (an empty `value` removes the key) and, when `save`,
/// saves the preferences through ui::hooks::get().save_prefs. False when the
/// key or the value is not valid, or `extra` is locked (nothing changes); true
/// otherwise, also when it was already so.
bool set_extra(const std::string& key, const std::string& value, bool save = true);

/// A flag of the environment, through ui::hooks::get().env_flag (its comment
/// says which).
bool env_flag(const char* name);

} // namespace ui
