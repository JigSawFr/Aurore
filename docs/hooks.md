# Hooks

What an app can plug into Aurore without forking it. The core's hooks live in `core/hooks.hpp`; Cadran's older ones (`ui::hooks`, [Cadran](cadran.md)) stay as they are.

## Two shapes

There are two kinds of hook and no third.

**An event** (`HookEvent<Ts...>`) tells every subscriber that something happened. Subscribers run in the order they subscribed; none of them decides anything.

**A decision** (`HookDecision<R, Args...>`) asks a question. Subscribers are asked in the order they subscribed, and the first one that returns a value gives the answer; returning `std::nullopt` passes the question on. When nobody answers (or nobody subscribed) the result is `nullopt` and the core does what it always did. A yes/no hook (a filter that consumes an input, a guard that refuses to leave a screen) is a `HookDecision<bool, …>`, read with `yes(…)`: true only when a subscriber answered true.

```cpp
#include <aurore/core/hooks.hpp>

// an event
HookEvent<int> changed("my.changed");
aurore::HookToken a = changed.subscribe([](int n) { /* … */ });
changed.fire(3);

// a decision
HookDecision<bool, const Notice&> sink("my.sink");
aurore::HookToken b = sink.subscribe([](const Notice& n) -> std::optional<bool> {
    if (n.isNoise()) return true;      // taken care of
    return std::nullopt;               // not mine: ask the next one
});
bool taken = sink.yes(notice);
```

## The token

`subscribe` returns a `HookToken`. The subscription lasts as long as the token: let it go out of scope, `reset()` it, or move another token over it, and the subscriber is unplugged. Keep the token in the object that owns the subscriber, so the two end together. `detach()` keeps the subscription for good (for a subscriber that lives as long as the program). A token is move-only and must not outlive its hook; the core's hooks live as long as the program.

A subscriber may subscribe, unplug itself or unplug another while it is called: the question or the event runs on a copy of the list.

## A hook nobody subscribed to costs nothing

`fire` and `decide` start with one atomic load. With no subscriber they return at once: no lock, no allocation, no callback built, no log line. A hook may therefore sit on the drawing path. When building the argument costs something, ask first: `if (hook.active()) …`.

## Threads

A subscriber runs on the thread that fires the event or asks the question; the hook's own documentation says which thread that is. Hooks of the drawing path run on the render thread; subscribing and unplugging are safe from any thread.

## Errors

A subscriber that throws is skipped, and the others still run; in a decision it counts as not answering. The first failure of a hook is a warning in the log, the next ones are debug lines.

## The log

The core's hooks write to the [Logger](../library/include/aurore/core/logger.hpp), each line starting with `hooks:`:

- Debug: a subscriber added to or removed from a hook (with how many are left), a subscriber that threw again.
- Verbose: each event fired (to how many subscribers), each decision asked (answered by which subscriber, or by none). A hook nobody subscribed to writes nothing.
- Warning: the first subscriber that throws, per hook.

The lines come from a trace function, `setHookTrace`, that `aurore::hooks()` points at the Logger on first use. A hook built by an app (as in the examples above) writes to it too once `aurore::hooks()` has been called, which `Application::init()` does.

## The registry

`aurore::hooks()` (also `Application::hooks()`) returns the `CoreHooks` the library offers. It is empty for now: each area adds its members there as it is opened to apps, and this page lists them. The plan is in the maintainer's study; the order is lifecycle and system events, then input and navigation, then the log, notices and sound, then style, resources, views and Cadran.

A hook added never changes a behaviour while no app subscribes to it: the reference screenshots and the benchmark stay as they are. A signature that has to change meaning is a `BREAKING CHANGE`. The core's hooks do not depend on Cadran (Apache 2.0); Cadran's own (GPLv3) stay in `ui::hooks`.

## Tests

`tests/host/hooks_tests.cpp` (the two shapes, the token, a subscriber that throws, threads; no window) and `tests/hooks_tests.cpp` (the registry and what reaches the log). `ctest -R hooks` runs both.
