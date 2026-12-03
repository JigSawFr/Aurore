// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: GPL-3.0-or-later

#include <aurore/cadran/ui/hooks.hpp>

#include <atomic>
#include <exception>

namespace ui::hooks
{

Hooks& get()
{
    static Hooks hooks;
    return hooks;
}

namespace
{
    const char* part_name(HeaderPart part)
    {
        switch (part)
        {
            case HeaderPart::MARK:
                return "mark";
            case HeaderPart::LANGUAGE:
                return "language";
            case HeaderPart::THEME:
                return "theme";
            case HeaderPart::TEXT_SIZE:
                return "text_size";
        }
        return "?";
    }
} // namespace

bool paint_header(NVGcontext* vg, HeaderPart part, float width, float height)
{
    const auto& painter = get().header_painter;
    if (!painter)
        return false;
    // Per part, whether it was already logged: a drawing runs every frame.
    static std::atomic<bool> announced[4];
    static std::atomic<bool> failed[4];
    static std::atomic<bool> declined[4];
    const size_t index = (size_t)part;
    bool taken         = false;
    nvgSave(vg);
    try
    {
        taken = painter(vg, part, width, height);
    }
    catch (const std::exception& e)
    {
        if (!failed[index].exchange(true))
            aurore::Logger::error("cadran: the app's header_painter threw on the {}: {}; Cadran draws it", part_name(part), e.what());
        else
            aurore::Logger::debug("cadran: the app's header_painter threw again on the {}: {}", part_name(part), e.what());
        taken = false;
    }
    catch (...)
    {
        if (!failed[index].exchange(true))
            aurore::Logger::error("cadran: the app's header_painter threw on the {}; Cadran draws it", part_name(part));
        taken = false;
    }
    nvgRestore(vg);
    if (taken && !announced[index].exchange(true))
        aurore::Logger::debug("cadran: the {} of the header is drawn by the app ({:.0f} x {:.0f})", part_name(part), width, height);
    else if (!taken && !failed[index].load() && !declined[index].exchange(true))
        aurore::Logger::verbose("cadran: the app's header_painter left the {} to Cadran", part_name(part));
    return taken;
}

} // namespace ui::hooks
