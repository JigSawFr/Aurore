// SPDX-FileCopyrightText: 2019 natinusala
// SPDX-FileCopyrightText: 2019 p-sam
// SPDX-License-Identifier: Apache-2.0

#pragma once

#ifdef ANDROID
#include <android/log.h>
#endif

#ifdef __PSV__
#include <psp2/kernel/clib.h>
#endif

#ifdef PS4
#include <orbis/libkernel.h>
#include <aurore/platforms/ps4/ps4_sysmodule.hpp>
#endif

#include <atomic>
#include <cstdio>
#include <ctime>
#include <format>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>
#include <aurore/core/event.hpp>
#include <aurore/core/hooks.hpp>
#include <aurore/core/time.hpp>

namespace aurore
{

enum class LogLevel
{
    LOG_ERROR = 0,
    LOG_WARNING,
    LOG_INFO,
    LOG_DEBUG,
    LOG_VERBOSE
};

#ifdef IOS
#define AURORE_ERROR_COLOR "🔴"
#define AURORE_WARNING_COLOR "🟠"
#define AURORE_INFO_COLOR "🔵"
#define AURORE_DEBUG_COLOR "🟢"
#define AURORE_VERBOSE_COLOR "⚪️"
#else
#define AURORE_ERROR_COLOR "[0;31m"
#define AURORE_WARNING_COLOR "[0;33m"
#define AURORE_INFO_COLOR "[0;34m"
#define AURORE_DEBUG_COLOR "[0;32m"
#define AURORE_VERBOSE_COLOR "[0;37m"
#endif

#define AURORE_LOG_ERROR(format, ...) aurore::Logger::error("{}:{} " format, __FILE__, __LINE__, ##__VA_ARGS__)
#define AURORE_LOG_WARNING(format, ...) aurore::Logger::warning("{}:{} " format, __FILE__, __LINE__, ##__VA_ARGS__)
#define AURORE_LOG_INFO(format, ...) aurore::Logger::info("{}:{} " format, __FILE__, __LINE__, ##__VA_ARGS__)
#define AURORE_LOG_DEBUG(format, ...) aurore::Logger::debug("{}:{} " format, __FILE__, __LINE__, ##__VA_ARGS__)
#define AURORE_LOG_VERBOSE(format, ...) aurore::Logger::verbose("{}:{} " format, __FILE__, __LINE__, ##__VA_ARGS__)

class Logger
{
  public:
    using TimePoint = std::chrono::system_clock::time_point;

    static void setLogLevel(LogLevel logLevel);

    static LogLevel getLogLevel();

    static void setLogOutput(std::FILE* logOut);

    /**
     * If sets to true, each log operation will lock a mutex, making the Logger thread-safe.
     */
    static void setThreadSafeLogging(bool threadSafeLogging);

    /**
     * Bounds the size of the file the log is written to (0, the default, keeps
     * it unbounded). Once a regular file reaches `limit` bytes only warnings
     * and errors are written, so the start of a session, where a failure
     * begins, is kept and a steady stream of debug lines cannot fill the SD
     * card. The size is read every 256 lines, so it may be passed by a few
     * kilobytes; output that is not a file (terminal, pipe) is not measured.
     */
    static void setLogFileLimit(std::size_t limit);

    /**
     * What a sink wants to see. `level` is the most verbose level it takes
     * (like setLogLevel: it gets that level and the more severe ones), whatever
     * the log output's own level is. `modules` limits it to lines of those
     * modules; empty takes every line. A line's module is the lower-case word
     * that starts it before a colon ("hooks: subscriber added…", see moduleOf).
     */
    struct SinkOptions
    {
        LogLevel level = LogLevel::LOG_INFO;
        std::vector<std::string> modules;
    };

    /// What a sink is given: the time, the level, the module ("" when the line has none) and the line as formatted (without the time and level).
    using Sink = std::function<void(TimePoint, LogLevel, const std::string&, const std::string&)>;

    /**
     * Plugs a named sink into the logger, for an app's own journal (a screen,
     * a file, a ring buffer) that the log output's level must not decide. The
     * level and the modules are checked before a line is formatted: when no
     * sink and no output wants a line, nothing is built for it (see isEnabled).
     * The sink is unplugged when the token goes (HookToken, core/hooks.hpp).
     *
     * A sink runs on the thread that logs, outside the logger's lock, so it
     * may add or remove sinks; it must not log itself (that would call it
     * again). A sink that throws is skipped. Several sinks may share a name.
     */
    [[nodiscard]] static HookToken addSink(std::string name, SinkOptions options, Sink sink);

    /// The names of the sinks plugged in, in the order they were added.
    static std::vector<std::string> getSinkNames();

    /**
     * True when a line at `level` (of `module`, when given) would go somewhere:
     * to the log output (its level reaches it; the module does not matter there)
     * or to a sink. Guards work that only the log needs:
     * `if (Logger::isEnabled(LogLevel::LOG_VERBOSE, "cache")) Logger::verbose("cache: " + dump());`
     */
    static bool isEnabled(LogLevel level, std::string_view module = {});

    /**
     * The module of a log line: its first word, lower case ([a-z][a-z0-9_.-]*),
     * when a colon and a space follow it, after the "file:line " that the
     * AURORE_LOG_* macros put in front. "" when the line has none.
     */
    static std::string moduleOf(std::string_view line);

    template <typename... Args>
    inline static void log(LogLevel level, std::string prefix, std::string color, std::format_string<Args...> format, Args&&... args)
    {
        // The output's level, or a sink that wants more: nothing is built otherwise
        const bool toOutput = Logger::logLevel >= level;
        const bool toSinks  = Logger::sinkLevel.load(std::memory_order_relaxed) >= static_cast<int>(level);
        if (!toOutput && !toSinks)
            return;

        TimePoint now = std::chrono::system_clock::now();
        uint64_t ms   = std::chrono::duration_cast<std::chrono::milliseconds>(
                          now.time_since_epoch())
                          .count()
            % 1000;

        // The format string is checked when compiled (std::format_string);
        // what may still throw here (no memory) is caught rather than ending
        // the program.
        std::string log;
        try
        {
            log = std::format(format, std::forward<Args>(args)...);
        }
        catch (const std::exception& e)
        {
            printf("! Invalid log format string: \"%s\": %s\n", format.get().data(), e.what());
            return;
        }

        if (toOutput)
        {
#ifdef PS4
            OrbisDateTime lt {};
            if (sceRtcGetCurrentClockLocalTime)
                sceRtcGetCurrentClockLocalTime(&lt);
#else
            std::time_t tt  = std::chrono::system_clock::to_time_t(now);
            std::tm time_tm = localTime(tt);
#endif
            std::unique_lock<std::mutex> lock;
            if (Logger::threadSafeLogging)
                lock = std::unique_lock { logMtx };

            std::FILE* out = resolveLogOutput();

            // A full log file takes no more debug lines; the sinks still get them
            if (!(Logger::logFileLimit != 0 && level > LogLevel::LOG_WARNING && logFileFull(out)))
            {
                try
                {
#ifdef IOS
                    if (out)
                        std::fputs(std::format("{:02d}:{:02d}:{:02d}.{:03d} {} {}\n", time_tm.tm_hour, time_tm.tm_min, time_tm.tm_sec, (int)ms, color, log).c_str(), out);
#elif defined(ANDROID)
                    __android_log_print(6 - (int)level, "aurore", "%02d:%02d:%02d.%03d %s\n", time_tm.tm_hour, time_tm.tm_min, time_tm.tm_sec, (int)ms, log.c_str());
#elif defined(__PSV__)
                    sceClibPrintf("%02d:%02d:%02d.%03d\033%s[%s]\033[0m %s\n", time_tm.tm_hour, time_tm.tm_min, time_tm.tm_sec, (int)ms, color.c_str(), prefix.c_str(), log.c_str());
#elif defined(PS4)
                    sceKernelDebugOutText(0, std::format("{:02d}:{:02d}:{:02d}.{:03d}\033{}[{}]\033[0m {}\n", lt.hour, lt.minute, lt.second, (int)ms, color, prefix, log).c_str());
#else
                    if (out)
                    {
                        const std::string line = std::format("{:02d}:{:02d}:{:02d}.{:03d}\033{}[{}]\033[0m {}\n", time_tm.tm_hour, time_tm.tm_min, time_tm.tm_sec, (int)ms, color, prefix, log);
                        std::fputs(line.c_str(), out);
                    }
#endif

                    logEvent.fire(now, level, log);
                }
                catch (const std::exception& e)
                {
                    // will be printed after the first line written (so after the log tag)
                    printf("! Log output failed: %s\n", e.what());
                }

                // Flush on every platform: once the output is not a terminal (nxlink
                // socket, file, pipe) stdio buffers it fully, and the lines a crash
                // leaves in the buffer are the ones needed to diagnose it.
                if (out)
                    fflush(out);
            }
        }

        // Outside the lock: a sink may add or remove sinks
        if (toSinks)
            Logger::dispatchToSinks(now, level, log);
    }

    template <typename... Args>
    inline static void error(std::format_string<Args...> format, Args&&... args)
    {
        Logger::log(LogLevel::LOG_ERROR, "ERROR", AURORE_ERROR_COLOR, format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    inline static void warning(std::format_string<Args...> format, Args&&... args)
    {
        Logger::log(LogLevel::LOG_WARNING, "WARNING", AURORE_WARNING_COLOR, format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    inline static void info(std::format_string<Args...> format, Args&&... args)
    {
        Logger::log(LogLevel::LOG_INFO, "INFO", AURORE_INFO_COLOR, format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    inline static void debug(std::format_string<Args...> format, Args&&... args)
    {
        Logger::log(LogLevel::LOG_DEBUG, "DEBUG", AURORE_DEBUG_COLOR, format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    inline static void verbose(std::format_string<Args...> format, Args&&... args)
    {
        Logger::log(LogLevel::LOG_VERBOSE, "VERBOSE", AURORE_VERBOSE_COLOR, format, std::forward<Args>(args)...);
    }

    static Event<TimePoint, LogLevel, std::string>* getLogEvent()
    {
        return &logEvent;
    }

  private:
    static void dispatchToSinks(TimePoint now, LogLevel level, const std::string& line);

    // The most verbose level any sink takes (as an int), -1 with no sink
    inline static std::atomic<int> sinkLevel { -1 };
    inline static std::mutex logMtx;
    inline static bool threadSafeLogging = true;
    inline static Event<TimePoint, LogLevel, std::string> logEvent;
    // Resolved on first use, not by a static initialiser: on newlib
    // (devkitPro) stdout can still be null when statics are initialised.
    static std::FILE* resolveLogOutput()
    {
        if (!logOutSet)
        {
            logOut    = stdout;
            logOutSet = true;
        }
        return logOut;
    }

    // True once the file passed its limit (setLogFileLimit); measured here,
    // with the lock held, so the notice is written once
    static bool logFileFull(std::FILE* out)
    {
        if (logFull)
            return true;
        if (!out || (++logWrites & 0xFF) != 0)
            return false;
        const long size = std::ftell(out);
        if (size < 0 || (std::size_t)size < logFileLimit)
            return false;
        logFull = true;
        std::fprintf(out, "log file reached %ld bytes, only warnings and errors follow\n", size);
        return true;
    }

    inline static std::size_t logFileLimit = 0;
    inline static std::size_t logWrites    = 0;
    inline static bool logFull             = false;
    inline static std::FILE* logOut        = nullptr;
    inline static bool logOutSet           = false;
    inline static LogLevel logLevel        = LogLevel::LOG_INFO;
};

} // namespace aurore
