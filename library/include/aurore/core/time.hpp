// SPDX-FileCopyrightText: 2021 natinusala
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <libretro-common/features/features_cpu.h>
#include <libretro-common/libretro.h>

#include <atomic>
#include <ctime>

#include <functional>
#include <vector>

namespace aurore
{

typedef retro_time_t Time;

namespace detail
{
    // A negative value: the real clock
    inline std::atomic<Time> simulatedTimeUsec { -1 };
    inline std::atomic<int64_t> simulatedWallTime { -1 };
    inline std::atomic<Time> simulatedWallTimeSetAt { 0 };
}

/**
 * Returns the current CPU time in microseconds: the simulated clock's while
 * one is set (setSimulatedTimeUsec()), else the system's monotonic clock.
 */
inline Time getCPUTimeUsec()
{
    Time simulated = detail::simulatedTimeUsec.load(std::memory_order_relaxed);
    return simulated >= 0 ? simulated : cpu_features_get_time_usec();
}

/**
 * Returns the system's monotonic clock in microseconds, even while a
 * simulated clock is set (to measure how long something really took).
 */
inline Time getRealTimeUsec()
{
    return cpu_features_get_time_usec();
}

/**
 * Replaces the clock read by getCPUTimeUsec() (animations, timers, delay(),
 * button repeat...) with one that only moves when told: frames then run
 * without waiting for real time, the same way every run. Used by the test
 * harness (aurore::test::Harness). A negative value goes back to the real clock.
 */
inline void setSimulatedTimeUsec(Time usec)
{
    detail::simulatedTimeUsec.store(usec, std::memory_order_relaxed);
}

inline bool isTimeSimulated()
{
    return detail::simulatedTimeUsec.load(std::memory_order_relaxed) >= 0;
}

/**
 * The wall clock (the dates and times shown), in seconds since the epoch:
 * the system's, or the one set with setSimulatedWallTime(), which moves on
 * with getCPUTimeUsec().
 */
inline std::time_t getWallTime()
{
    int64_t start = detail::simulatedWallTime.load(std::memory_order_relaxed);
    if (start < 0)
        return std::time(nullptr);
    return (std::time_t)(start + (getCPUTimeUsec() - detail::simulatedWallTimeSetAt.load(std::memory_order_relaxed)) / 1000000);
}

/**
 * Sets the wall clock to `seconds` since the epoch from now on (the test
 * harness: the same date on every screenshot). A negative value goes back
 * to the system's.
 */
inline void setSimulatedWallTime(int64_t seconds)
{
    detail::simulatedWallTimeSetAt.store(getCPUTimeUsec(), std::memory_order_relaxed);
    detail::simulatedWallTime.store(seconds, std::memory_order_relaxed);
}

/**
 * std::localtime() without its shared buffer: safe on any thread (the
 * logger runs on the task thread too).
 */
inline std::tm localTime(std::time_t time)
{
    std::tm result {};
#ifdef _WIN32
    localtime_s(&result, &time);
#else
    localtime_r(&time, &result);
#endif
    return result;
}

/**
 * Milliseconds elapsed between two microsecond clock reads, without losing the
 * sub-millisecond part: it is carried to the next call, so a 16.6 ms refresh
 * period advances the animations by 16 or 17 ms, never by 16 every time (which
 * runs them 4% slow) and the sum of the deltas is the real elapsed time.
 * `prevUsec` is 0 until the first read, which returns 0.
 */
inline Time elapsedMillis(Time nowUsec, Time& prevUsec, Time& carryUsec)
{
    if (prevUsec == 0)
    {
        prevUsec  = nowUsec;
        carryUsec = 0;
        return 0;
    }
    const Time total = nowUsec - prevUsec + carryUsec;
    prevUsec         = nowUsec;
    if (total <= 0)
    {
        carryUsec = 0;
        return 0;
    }
    carryUsec = total % 1000;
    return total / 1000;
}

typedef std::function<void()> TickingGenericCallback;

typedef std::function<void(bool)> TickingEndCallback;
typedef TickingGenericCallback TickingTickCallback;

// Interface representing something that "ticks" every frame for a certain amount of frames,
// like a timer, an animation, a background task...
// The library manages a list of running tickings. Each ticking is reponsible for managing its own
// lifetime by returning true or false in onUpdate.
class Ticking
{
  public:
    virtual ~Ticking();

    /**
     * Starts the ticking, pushing it to the list of running tickings.
     * If the ticking is finished, it will be restarted.
     * If the ticking is already running, this method will have no effect.
     */
    void start();

    /**
     * Stops the ticking if it was running, and executes the end callback.
     */
    void stop();

    /**
     * Sets a callback to be executed when the
     * ticking finishes.
     * The callback argument will be set to true if the ticking stopped
     * on its own, false if it was stopped early by the user.
     */
    void setEndCallback(TickingEndCallback endCallback);

    /**
     * Sets a callback to be executed at every tick
     * until the ticking finishes.
     *
     * The last animation tick will execute the tick callback
     * then the end callback.
     */
    void setTickCallback(TickingTickCallback tickCallback);

    /**
     * Returns true if the ticking is currently running.
     */
    bool isRunning();

    /**
     * Called internally by the main loop. Takes all running tickings
     * and updates them.
     */
    static void updateTickings();

    /**
     * Whether this ticking changes what is on screen by running, so that
     * every frame must be drawn while it does (redraw on demand,
     * Application::setRedrawOnDemand). True for animations. A timer that
     * only calls back now and then says false: what its callback changes
     * asks for its own redraw (invalidate(), requestRedraw()), and the frames
     * between two of its turns are not drawn for nothing.
     */
    virtual bool drivesRedraw() const { return true; }

    inline static std::vector<Ticking*> runningTickings;

  protected:
    /**
     * Executed every frame while the ticking lives.
     * Delta is the time difference in ms between the last frame
     * and the current one.
     * Must return false if the ticking is finished and should be
     * removed from the list of active tickings.
     * The end callback will automatically be called then.
     */
    virtual bool onUpdate(Time delta) = 0;

    /**
     * Called when the ticking becomes active.
     */
    virtual void onStart() {};

    /**
     * Called when the ticking is stopped, either by the user
     * or because it finished.
     */
    virtual void onStop() {};

  private:
    void stop(bool finished);

    bool running = false;

    TickingEndCallback endCallback   = [](bool finished) {};
    TickingTickCallback tickCallback = [] {};
};

// Represents a "finite" ticking that runs for a known amount of time
// and can be seek / reset / rewound.
class FiniteTicking : public Ticking
{
  public:
    /**
     * Rewinds the ticking to go back to the beginning
     * without losing its state (as opposed to reset() that clears
     * everything in the ticking).
     * Does not start or stop it.
     */
    void rewind();

    /**
     * Stops and resets the ticking, clearing its state
     * in the process (as opposed to rewind() that just restarts
     * the ticking from the beginning without losing the state).
     */
    void reset();

  protected:
    /**
     * Called when the ticking gets rewound.
     */
    virtual void onRewind() {};

    /**
     * Called when the ticking gets reset.
     */
    virtual void onReset() {};
};

} // namespace aurore
