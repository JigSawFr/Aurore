// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

#include <mutex>

#include <aurore/core/application.hpp>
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
