// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

#include <format>
#include <mutex>
#include <string>
#include <utility>

#include <aurore/core/application.hpp>
#include <aurore/core/hook_types.hpp>
#include <aurore/core/hooks.hpp>
#include <aurore/core/logger.hpp>

namespace aurore
{

namespace
{

    void traceToLogger(hooks_detail::TraceKind kind, const char* hook, std::size_t detail)
    {
        using hooks_detail::TraceKind;
        switch (kind)
        {
            case TraceKind::Subscribed:
                Logger::debug("hooks: subscriber added to {} ({} now)", hook, detail);
                break;
            case TraceKind::Unsubscribed:
                Logger::debug("hooks: subscriber removed from {} ({} left)", hook, detail);
                break;
            case TraceKind::Fired:
                Logger::verbose("hooks: {} fired to {} subscriber(s)", hook, detail);
                break;
            case TraceKind::Decided:
                if (detail == 0)
                    Logger::verbose("hooks: {} asked, nobody answered", hook);
                else
                    Logger::verbose("hooks: {} answered by subscriber {}", hook, detail);
                break;
            case TraceKind::Failed:
                Logger::warning("hooks: a subscriber of {} threw, skipped (the next ones are logged at debug level)", hook);
                break;
            case TraceKind::FailedAgain:
                Logger::debug("hooks: a subscriber of {} threw, skipped", hook);
                break;
            case TraceKind::Slow:
                Logger::warning("hooks: {} took {} us, over the {} us limit (the next ones are logged at debug level)", hook, detail, hooks_detail::slowSlot().load());
                break;
            case TraceKind::SlowAgain:
                Logger::debug("hooks: {} took {} us", hook, detail);
                break;
        }
    }

} // namespace

const char* toString(NavigationKind kind)
{
    switch (kind)
    {
        case NavigationKind::PUSH:
            return "push";
        case NavigationKind::POP:
            return "pop";
        case NavigationKind::REPLACE:
            return "replace";
    }
    return "unknown";
}

const char* toString(const InputEvent& event)
{
    // Read right away by the log: one buffer per thread, valid until the next call
    thread_local std::string text;
    if (event.kind == InputEvent::Kind::KEY)
        text = std::format("key {} (modifiers {}){}", std::to_underlying(event.key), event.modifiers, event.repeating ? ", repeating" : "");
    else
        text = std::format("button {}{}", std::to_underlying(event.button), event.repeating ? ", repeating" : "");
    return text.c_str();
}

const char* toString(SystemState state)
{
    switch (state)
    {
        case SystemState::FOCUS_GAINED:
            return "focus gained";
        case SystemState::FOCUS_LOST:
            return "focus lost";
        case SystemState::SCREEN_REST_WARNING:
            return "screen rest warning";
        case SystemState::SCREEN_REST_STARTED:
            return "screen rest started";
        case SystemState::SCREEN_REST_ENDED:
            return "screen rest ended";
    }
    return "unknown";
}

CoreHooks& hooks()
{
    static CoreHooks instance;
    static std::once_flag wired;
    std::call_once(wired, []
        { setHookTrace(&traceToLogger); });
    return instance;
}

CoreHooks& Application::hooks()
{
    return aurore::hooks();
}

}; // namespace aurore
