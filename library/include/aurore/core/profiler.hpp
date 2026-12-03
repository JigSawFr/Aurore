// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <aurore/core/event.hpp>
#include <aurore/core/hooks.hpp>
#include <aurore/core/time.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace aurore
{

// What one iteration of the main loop cost, measured while the Profiler is
// enabled. Times are real microseconds, even under the test harness'
// simulated clock.
struct FrameProfile
{
    Time events    = 0; // the platform's event pump (Platform::mainLoopIteration, which may wait)
    Time input     = 0; // touch, mouse, buttons and keys handled
    Time update    = 0; // highlight, tickings, sync tasks, run loop event, views deleted
    Time layout    = 0; // yoga layout, wherever it ran (not counted in the phase it ran in)
    Time draw      = 0; // the views, highlight and notifications drawn into nanovg
    Time inspector = 0; // the inspector's panel drawn, while it is open
    Time flush     = 0; // nanovg's flush (nvgEndFrame)
    Time swap      = 0; // VideoContext::endFrame (buffer swap, present)
    Time total     = 0;
    Time interval  = 0; // since the iteration before started (0 for the first one measured)

    uint32_t layouts      = 0; // layout passes (a tree laid out from its root)
    uint32_t viewsLaidOut = 0; // views given a new layout (yoga NodeLayout events)
    uint32_t drawCalls    = 0; // nanovg's draw calls for the views (the inspector's not counted)
    uint32_t triangles    = 0; // and their triangles
    uint64_t allocations  = 0; // through the allocation counter, 0 without one
    bool drawn            = false; // false: redraw on demand skipped the frame
};

// One figure of the app's own that the Profiler samples with every frame it
// measures (Profiler::addCounter): the entities alive, the bytes in a pool,
// the requests in flight. `average` and `max` cover the last COUNTER_WINDOW
// samples; `samples` is how many of them there are so far.
struct CounterSample
{
    std::string name;
    std::string unit; // "" for a plain number
    double value     = 0; // the last sample
    double average   = 0;
    double max       = 0;
    uint32_t samples = 0;
};

// Per-frame cost of the main loop: time per phase, layouts, allocations.
// Off by default; on with setEnabled(true) or AURORE_PROFILE=1 in the
// environment (desktop), which also logs averages every 120 frames. The
// inspector's panel shows it, and measures while it is open.
// The bench (tests/bench.cpp) reads it frame by frame.
class Profiler
{
  public:
    static void setEnabled(bool enabled);
    static bool isEnabled() { return enabled; }

    // Enabled, or the inspector open
    static bool isMeasuring();

    // The last main-loop iteration measured
    static const FrameProfile& getLastFrame() { return last; }

    // Fired after each iteration measured; getLastFrame() has it
    static Event<>* getFrameEvent() { return &frameEvent; }

    // A function returning the number of allocations made so far. Counting
    // them is the program's business (a replaced global operator new, as
    // the bench does); without one, allocations stay 0.
    static void setAllocationCounter(std::function<uint64_t()> counter) { allocationCounter = std::move(counter); }

    /**
     * Adds a counter of the app's own: `read` is called once per frame the
     * Profiler measures (on the thread that runs the main loop, at the end of
     * the frame, so it must be quick and must not log, draw or change the view
     * tree), and its value is kept with the frame's. The Inspector shows the
     * counters in a panel of their own; with AURORE_PROFILE the averages are
     * logged with the frame's every 120 frames. A counter whose `read` throws
     * is skipped for that frame (a warning the first time, debug lines after).
     * The counter lasts as long as the token (docs/hooks.md); several counters
     * may share a name. Not read while nothing measures: no cost then.
     */
    [[nodiscard]] static HookToken addCounter(std::string name, std::function<double()> read, std::string unit = {});

    /// The counters, in the order they were added, with what they last read.
    static std::vector<CounterSample> getCounters();

    /// How many samples a counter's average and maximum cover.
    static constexpr uint32_t COUNTER_WINDOW = 120;

    // The library's own calls
    enum class Phase
    {
        EVENTS,
        INPUT,
        UPDATE,
        DRAW,
        INSPECTOR,
        FLUSH,
        SWAP,
    };
    static void beginFrame();
    static void endPhase(Phase phase);
    static void endFrame(bool drawn);
    static void addLayout(Time duration);
    static void addViewLaidOut();
    static void setDrawStats(uint32_t drawCalls, uint32_t triangles);

  private:
    inline static bool enabled = false;
    inline static bool logging = false;
    inline static FrameProfile current;
    inline static FrameProfile last;
    inline static Time phaseStart           = 0;
    inline static Time frameStart           = 0;
    inline static Time lastStart            = 0; // frameStart of the iteration before
    inline static Time layoutMark           = 0; // current.layout when the phase started
    inline static uint64_t allocationsStart = 0;
    inline static Event<> frameEvent;
    inline static std::function<uint64_t()> allocationCounter;
};

} // namespace aurore
