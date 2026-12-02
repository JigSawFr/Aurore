// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <iterator>
#include <list>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

#include <aurore/core/event.hpp>

namespace aurore
{

// The core's hooks: what an app can plug into without forking the library.
// docs/hooks.md has the whole picture; the short version:
//
// - There are two shapes, no third. A HookEvent tells every subscriber that
//   something happened and decides nothing. A HookDecision asks its
//   subscribers a question, in the order they subscribed, and the first one
//   that answers wins.
// - A hook nobody subscribed to costs one atomic load: nothing is allocated,
//   no lock is taken, no callback is built, so it may sit on the drawing path.
// - subscribe() returns a HookToken. The subscription lasts as long as the
//   token: drop it and the hook is unplugged.
// - A subscriber that throws is skipped (and, for a decision, counts as not
//   answering); the first failure of a hook is a warning, the next ones are
//   debug lines.
//
// A hook is named. The name is what the log says (module "hooks").

namespace hooks_detail
{

    enum class TraceKind
    {
        Subscribed, // detail: the subscribers now
        Unsubscribed, // detail: the subscribers left
        Fired, // detail: the subscribers called
        Decided, // detail: the answering subscriber (1 for the first), 0 for none
        Failed, // a subscriber threw: the first time for this hook
        FailedAgain, // and the next times
    };

    using TraceFn = void (*)(TraceKind kind, const char* hook, std::size_t detail);

    inline std::atomic<TraceFn>& traceSlot()
    {
        static std::atomic<TraceFn> slot { nullptr };
        return slot;
    }

    inline void trace(TraceKind kind, const char* hook, std::size_t detail)
    {
        if (TraceFn fn = traceSlot().load(std::memory_order_acquire))
            fn(kind, hook, detail);
    }

    // A subscriber that throws: tell the log, once loudly
    inline void failed(std::atomic<bool>& reported, const char* hook)
    {
        const bool first = !reported.exchange(true, std::memory_order_relaxed);
        trace(first ? TraceKind::Failed : TraceKind::FailedAgain, hook, 0);
    }

} // namespace hooks_detail

// Where the hooks write what they do. The library sets it (to the Logger)
// when hooks() is first called; a program that uses the hook types alone
// sets its own, or none (the default: silent). Not thread-safe against a
// hook running at the same time; call it once, at the start.
inline void setHookTrace(hooks_detail::TraceFn fn)
{
    hooks_detail::traceSlot().store(fn, std::memory_order_release);
}

// One subscription, unplugged when the token is destroyed or reset().
// Move-only. The hook must outlive its tokens (the core's hooks live as long
// as the program).
class HookToken
{
  public:
    HookToken() = default;
    explicit HookToken(std::function<void()> unplug)
        : unplug(std::move(unplug))
    {
    }
    HookToken(const HookToken&)            = delete;
    HookToken& operator=(const HookToken&) = delete;
    HookToken(HookToken&& other) noexcept
        : unplug(std::exchange(other.unplug, nullptr))
    {
    }
    HookToken& operator=(HookToken&& other) noexcept
    {
        if (this != &other)
        {
            this->reset();
            this->unplug = std::exchange(other.unplug, nullptr);
        }
        return *this;
    }
    ~HookToken() { this->reset(); }

    // Unplugs now (nothing if already done)
    void reset()
    {
        if (auto fn = std::exchange(this->unplug, nullptr))
            fn();
    }

    // Keeps the subscription for good: the token no longer unplugs it
    void detach() { this->unplug = nullptr; }

    explicit operator bool() const { return static_cast<bool>(this->unplug); }

  private:
    std::function<void()> unplug;
};

// An event: many subscribers, none decides. Fired on the thread that fires it.
template <typename... Ts>
class HookEvent
{
  public:
    using Callback = std::function<void(Ts...)>;

    explicit HookEvent(const char* name)
        : name(name)
    {
    }
    HookEvent(const HookEvent&)            = delete;
    HookEvent& operator=(const HookEvent&) = delete;

    [[nodiscard]] HookToken subscribe(Callback cb)
    {
        auto wrapped = [this, cb = std::move(cb)](Ts... args)
        {
            try
            {
                cb(args...);
            }
            catch (...)
            {
                hooks_detail::failed(this->reported, this->name);
            }
        };
        auto subscription = this->event.subscribe(std::move(wrapped));
        const auto now    = this->count.fetch_add(1, std::memory_order_relaxed) + 1;
        hooks_detail::trace(hooks_detail::TraceKind::Subscribed, this->name, now);
        return HookToken([this, subscription]
            {
                this->event.unsubscribe(subscription);
                const auto left = this->count.fetch_sub(1, std::memory_order_relaxed) - 1;
                hooks_detail::trace(hooks_detail::TraceKind::Unsubscribed, this->name, left); });
    }

    // True when someone is subscribed: guard work that only the hook needs
    [[nodiscard]] bool active() const { return this->count.load(std::memory_order_relaxed) != 0; }
    [[nodiscard]] std::size_t subscribers() const { return this->count.load(std::memory_order_relaxed); }

    // Calls every subscriber; false (and nothing else) when there are none
    bool fire(Ts... args)
    {
        if (!this->active())
            return false;
        hooks_detail::trace(hooks_detail::TraceKind::Fired, this->name, this->subscribers());
        return this->event.fire(args...);
    }

  private:
    const char* name;
    Event<Ts...> event;
    std::atomic<std::size_t> count { 0 };
    std::atomic<bool> reported { false };
};

// A decision: the subscribers are asked in the order they subscribed, and the
// first one that returns a value gives the answer; nullopt passes the question
// on. Nobody answers (or nobody subscribed): nullopt, the core does what it
// always did. Asked on the thread that asks.
template <typename R, typename... Args>
class HookDecision
{
  public:
    using Callback = std::function<std::optional<R>(Args...)>;

    explicit HookDecision(const char* name)
        : name(name)
    {
    }
    HookDecision(const HookDecision&)            = delete;
    HookDecision& operator=(const HookDecision&) = delete;

    [[nodiscard]] HookToken subscribe(Callback cb)
    {
        std::size_t now = 0;
        typename std::list<Callback>::iterator it;
        {
            std::lock_guard<std::mutex> guard(this->mutex);
            this->chain.push_back(std::move(cb));
            it  = std::prev(this->chain.end());
            now = this->chain.size();
            this->count.store(now, std::memory_order_relaxed);
        }
        hooks_detail::trace(hooks_detail::TraceKind::Subscribed, this->name, now);
        return HookToken([this, it]
            {
                std::size_t left = 0;
                {
                    std::lock_guard<std::mutex> guard(this->mutex);
                    this->chain.erase(it);
                    left = this->chain.size();
                    this->count.store(left, std::memory_order_relaxed);
                }
                hooks_detail::trace(hooks_detail::TraceKind::Unsubscribed, this->name, left); });
    }

    [[nodiscard]] bool active() const { return this->count.load(std::memory_order_relaxed) != 0; }
    [[nodiscard]] std::size_t subscribers() const { return this->count.load(std::memory_order_relaxed); }

    // The first answer, nullopt when nobody gives one
    std::optional<R> decide(Args... args)
    {
        if (!this->active())
            return std::nullopt;

        // A subscriber may subscribe or unplug while it is asked: walk a copy,
        // without the lock
        std::list<Callback> snapshot;
        {
            std::lock_guard<std::mutex> guard(this->mutex);
            snapshot = this->chain;
        }
        std::size_t position = 0;
        for (Callback& cb : snapshot)
        {
            position++;
            try
            {
                if (std::optional<R> answer = cb(args...))
                {
                    hooks_detail::trace(hooks_detail::TraceKind::Decided, this->name, position);
                    return answer;
                }
            }
            catch (...)
            {
                hooks_detail::failed(this->reported, this->name);
            }
        }
        hooks_detail::trace(hooks_detail::TraceKind::Decided, this->name, 0);
        return std::nullopt;
    }

    // For a yes/no hook (a filter that consumes, a guard that refuses): true
    // when a subscriber answered true, false when none did
    bool yes(Args... args)
        requires std::is_same_v<R, bool>
    {
        return this->decide(args...).value_or(false);
    }

  private:
    const char* name;
    std::mutex mutex;
    std::list<Callback> chain;
    std::atomic<std::size_t> count { 0 };
    std::atomic<bool> reported { false };
};

// What the core lets an app plug into. Each domain adds its members here
// (docs/hooks.md lists them as they come). Nothing yet: the shapes above are
// what the next ones are built on.
struct CoreHooks
{
};

// The core's hooks. Created on first use, alive until the program ends. The
// first call also points the hook trace at the Logger (module "hooks": Debug
// when a subscriber comes or goes, Verbose for each call, Warning for a
// subscriber that throws).
CoreHooks& hooks();

}; // namespace aurore
