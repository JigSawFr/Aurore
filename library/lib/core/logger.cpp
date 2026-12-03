// SPDX-FileCopyrightText: 2019 natinusala
// SPDX-FileCopyrightText: 2019 p-sam
// SPDX-License-Identifier: Apache-2.0

#include <stdio.h>
#include <algorithm>
#include <format>
#include <iterator>

#include <aurore/core/logger.hpp>

namespace aurore
{

void Logger::setLogLevel(LogLevel newLogLevel)
{
    Logger::logLevel = newLogLevel;
}

LogLevel Logger::getLogLevel()
{
    return Logger::logLevel;
}

void Logger::setLogOutput(std::FILE* newLogOut)
{
    std::lock_guard<std::mutex> lock(logMtx);
    Logger::logOut    = newLogOut;
    Logger::logOutSet = true;
}

void Logger::setLogFileLimit(std::size_t limit)
{
    std::lock_guard<std::mutex> lock(logMtx);
    Logger::logFileLimit = limit;
    Logger::logWrites    = 0;
    Logger::logFull      = false;
}

namespace
{
    struct Entry
    {
        std::string name;
        Logger::SinkOptions options;
        Logger::Sink sink;
    };

    // Never destroyed: a token or a log line may come after the statics are gone
    struct SinkState
    {
        std::mutex mutex;
        std::list<std::shared_ptr<const Entry>> list;
    };

    SinkState& sinkState()
    {
        static SinkState* state = new SinkState;
        return *state;
    }

    bool wants(const Entry& entry, LogLevel level, std::string_view module, bool anyModule)
    {
        if (static_cast<int>(entry.options.level) < static_cast<int>(level))
            return false;
        if (entry.options.modules.empty() || anyModule)
            return true;
        return std::find(entry.options.modules.begin(), entry.options.modules.end(), module) != entry.options.modules.end();
    }

    // The most verbose level a sink takes; call with the sink lock held
    int mostVerbose()
    {
        int most = -1;
        for (const auto& entry : sinkState().list)
            most = std::max(most, static_cast<int>(entry->options.level));
        return most;
    }

    const char* levelName(LogLevel level)
    {
        switch (level)
        {
            case LogLevel::LOG_ERROR:
                return "error";
            case LogLevel::LOG_WARNING:
                return "warning";
            case LogLevel::LOG_INFO:
                return "info";
            case LogLevel::LOG_DEBUG:
                return "debug";
            case LogLevel::LOG_VERBOSE:
                return "verbose";
        }
        return "unknown";
    }
} // namespace

HookToken Logger::addSink(std::string name, SinkOptions options, Sink sink)
{
    auto entry        = std::make_shared<const Entry>(Entry { std::move(name), std::move(options), std::move(sink) });
    std::size_t count = 0;
    std::list<std::shared_ptr<const Entry>>::iterator position;
    {
        std::lock_guard<std::mutex> lock(sinkState().mutex);
        sinkState().list.push_back(entry);
        position = std::prev(sinkState().list.end());
        count    = sinkState().list.size();
        Logger::sinkLevel.store(mostVerbose(), std::memory_order_relaxed);
    }

    std::string modules;
    for (const std::string& module : entry->options.modules)
        modules += (modules.empty() ? "" : ", ") + module;
    Logger::debug("logger: sink \"{}\" added, up to {}, {} ({} sink(s) now)", entry->name, levelName(entry->options.level), modules.empty() ? "all modules" : "modules " + modules, count);

    return HookToken([entry, position]
        {
            std::size_t left = 0;
            {
                std::lock_guard<std::mutex> lock(sinkState().mutex);
                sinkState().list.erase(position);
                left = sinkState().list.size();
                Logger::sinkLevel.store(mostVerbose(), std::memory_order_relaxed);
            }
            Logger::debug("logger: sink \"{}\" removed ({} left)", entry->name, left); });
}

std::vector<std::string> Logger::getSinkNames()
{
    std::lock_guard<std::mutex> lock(sinkState().mutex);
    std::vector<std::string> names;
    for (const auto& entry : sinkState().list)
        names.push_back(entry->name);
    return names;
}

bool Logger::isEnabled(LogLevel level, std::string_view module)
{
    if (Logger::logLevel >= level)
        return true;
    if (Logger::sinkLevel.load(std::memory_order_relaxed) < static_cast<int>(level))
        return false;
    std::lock_guard<std::mutex> lock(sinkState().mutex);
    return std::any_of(sinkState().list.begin(), sinkState().list.end(), [&](const auto& entry)
        { return wants(*entry, level, module, module.empty()); });
}

std::string Logger::moduleOf(std::string_view line)
{
    // Skip the "file:line " that the AURORE_LOG_* macros put first
    const std::size_t space = line.find(' ');
    if (space != std::string_view::npos)
    {
        const std::string_view first = line.substr(0, space);
        const std::size_t colon      = first.rfind(':');
        if (colon != std::string_view::npos && colon + 1 < first.size()
            && std::all_of(first.begin() + colon + 1, first.end(), [](char c)
                { return c >= '0' && c <= '9'; }))
            line.remove_prefix(space + 1);
    }

    if (line.empty() || line[0] < 'a' || line[0] > 'z')
        return {};
    std::size_t end = 1;
    while (end < line.size())
    {
        const char c = line[end];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-'))
            break;
        end++;
    }
    if (end + 1 < line.size() && line[end] == ':' && line[end + 1] == ' ')
        return std::string(line.substr(0, end));
    return {};
}

void Logger::dispatchToSinks(TimePoint now, LogLevel level, const std::string& line)
{
    // The sinks that take this line, copied so that they run without the lock
    std::vector<std::shared_ptr<const Entry>> taking;
    std::string module;
    bool computed = false;
    {
        std::lock_guard<std::mutex> lock(sinkState().mutex);
        for (const auto& entry : sinkState().list)
        {
            if (static_cast<int>(entry->options.level) < static_cast<int>(level))
                continue;
            if (!entry->options.modules.empty() && !computed)
            {
                module   = moduleOf(line);
                computed = true;
            }
            if (wants(*entry, level, module, false))
                taking.push_back(entry);
        }
    }
    if (taking.empty())
        return;
    if (!computed)
        module = moduleOf(line);

    for (const auto& entry : taking)
    {
        try
        {
            entry->sink(now, level, module, line);
        }
        catch (...)
        {
            // Nothing to say it with: the sink may be the journal itself
        }
    }
}

void Logger::setThreadSafeLogging(bool newThreadSafeLogging)
{
    Logger::threadSafeLogging = newThreadSafeLogging;
}

} // namespace aurore
