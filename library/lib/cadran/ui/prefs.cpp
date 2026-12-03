// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: GPL-3.0-or-later

#include <aurore/cadran/ui/hooks.hpp>
#include <aurore/cadran/ui/prefs.hpp>
#include <aurore/core/util.hpp>

#include <cctype>
#include <cstdlib>
#include <string>

namespace ui
{

namespace
{
    Prefs s_defaults;
    Prefs* s_prefs = &s_defaults;
} // namespace

Prefs& prefs()
{
    return *s_prefs;
}

void use_prefs(Prefs& p)
{
    s_prefs = &p;
}

namespace
{
    constexpr size_t EXTRA_KEY_MAX   = 64;
    constexpr size_t EXTRA_VALUE_MAX = 4096;

    bool valid_extra_key(const std::string& key)
    {
        if (key.empty() || key.size() > EXTRA_KEY_MAX)
            return false;
        for (char c : key)
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-' || c == '/'))
                return false;
        return true;
    }
} // namespace

bool load_extra(int schema, std::map<std::string, std::string> values)
{
    Prefs& p       = prefs();
    p.extra_locked = false;
    p.extra.clear();
    if (schema > EXTRA_SCHEMA)
    {
        p.extra_locked = true;
        aurore::Logger::warning("prefs: extra settings come from a newer version (schema {}, this one reads up to {}): "
                                "none read, none written",
            schema, EXTRA_SCHEMA);
        return false;
    }
    if (schema <= 0)
    {
        if (!values.empty())
            aurore::Logger::warning("prefs: {} extra settings without a schema, not read", values.size());
        else
            aurore::Logger::debug("prefs: no extra settings saved yet");
        return true;
    }
    size_t dropped = 0;
    for (auto& [key, value] : values)
    {
        if (!valid_extra_key(key) || value.size() > EXTRA_VALUE_MAX)
        {
            aurore::Logger::warning("prefs: extra setting \"{}\" is not valid ({} bytes), left out", key, value.size());
            dropped++;
            continue;
        }
        aurore::Logger::verbose("prefs: extra {} = \"{}\"", key, value);
        p.extra[key] = std::move(value);
    }
    aurore::Logger::debug("prefs: {} extra settings read (schema {}{})", p.extra.size(), schema,
        dropped ? ", " + std::to_string(dropped) + " left out" : "");
    return true;
}

std::string extra_value(const std::string& key, const std::string& fallback)
{
    const auto& extra = prefs().extra;
    const auto it     = extra.find(key);
    if (it == extra.end())
    {
        aurore::Logger::verbose("prefs: extra {} is not set, \"{}\"", key, fallback);
        return fallback;
    }
    return it->second;
}

bool set_extra(const std::string& key, const std::string& value, bool save)
{
    Prefs& p = prefs();
    if (!valid_extra_key(key))
    {
        aurore::Logger::error("prefs: extra setting \"{}\" refused: a key is 1 to {} of a-z, 0-9, _ . - /", key, EXTRA_KEY_MAX);
        return false;
    }
    if (value.size() > EXTRA_VALUE_MAX)
    {
        aurore::Logger::error("prefs: extra {} refused: {} bytes, the most is {}", key, value.size(), EXTRA_VALUE_MAX);
        return false;
    }
    if (p.extra_locked)
    {
        aurore::Logger::warning("prefs: extra {} not changed: the saved ones come from a newer version and are kept", key);
        return false;
    }
    const auto it = p.extra.find(key);
    if ((it == p.extra.end() && value.empty()) || (it != p.extra.end() && it->second == value))
    {
        aurore::Logger::verbose("prefs: extra {} is already \"{}\"", key, value);
        return true;
    }
    if (value.empty())
    {
        p.extra.erase(key);
        aurore::Logger::debug("prefs: extra {} removed", key);
    }
    else
    {
        p.extra[key] = value;
        aurore::Logger::debug("prefs: extra {} = \"{}\"", key, value);
    }
    if (save)
    {
        if (!hooks::get().save_prefs)
            aurore::Logger::info("prefs: extra {} changed, the app has no save_prefs: it lasts until quitting", key);
        else if (!hooks::get().save_prefs())
            aurore::Logger::warning("prefs: extra {} changed but the preferences could not be saved", key);
    }
    return true;
}

bool env_flag(const char* name)
{
    if (hooks::get().env_flag)
        return hooks::get().env_flag(name);
#if defined(__SWITCH__) || !defined(AURORE_DEV_TOOLS)
    (void)name;
    return false;
#else
    const char* v = aurore::environmentVariable(name);
    if (!v)
        return false;
    std::string value(v);
    for (char& c : value)
        c = (char)std::tolower((unsigned char)c);
    return value == "1" || value == "true" || value == "yes";
#endif
}

} // namespace ui
