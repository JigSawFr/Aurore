// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

// Application::hooks(): the same registry as aurore::hooks(), and what the hooks
// write to the Logger (module "hooks"). The hook shapes themselves are in tests/host.

#include <aurore.hpp>
#include <aurore/core/hooks.hpp>
#include <aurore/test/harness.hpp>

#include <string>
#include <vector>

AURORE_TEST(hooks_is_one_registry)
{
    AURORE_CHECK(&aurore::Application::hooks() == &aurore::hooks());
}

AURORE_TEST(hooks_write_to_the_log)
{
    const aurore::LogLevel before = aurore::Logger::getLogLevel();
    aurore::Logger::setLogLevel(aurore::LogLevel::LOG_VERBOSE);
    aurore::hooks(); // wires the trace

    std::vector<std::pair<aurore::LogLevel, std::string>> lines;
    auto sub = aurore::Logger::getLogEvent()->subscribe([&](aurore::Logger::TimePoint, aurore::LogLevel level, std::string line)
        { lines.emplace_back(level, std::move(line)); });

    auto count = [&](aurore::LogLevel level, const std::string& needle)
    {
        int n = 0;
        for (auto& [l, s] : lines)
            n += l == level && s.find(needle) != std::string::npos;
        return n;
    };

    aurore::HookEvent<int> e("test.hooks_log");
    aurore::HookDecision<int> d("test.hooks_log_decision");
    {
        auto t = e.subscribe([](int) {});
        auto u = e.subscribe([](int) -> void
            { throw 1; });
        auto v = d.subscribe([]() -> std::optional<int>
            { return 1; });
        e.fire(1);
        e.fire(2);
        d.decide();
    }

    AURORE_CHECK_EQ(count(aurore::LogLevel::LOG_DEBUG, "subscriber added to test.hooks_log "), 2);
    AURORE_CHECK_EQ(count(aurore::LogLevel::LOG_DEBUG, "subscriber removed from test.hooks_log "), 2);
    AURORE_CHECK_EQ(count(aurore::LogLevel::LOG_VERBOSE, "test.hooks_log fired to"), 2);
    AURORE_CHECK_EQ(count(aurore::LogLevel::LOG_VERBOSE, "test.hooks_log_decision answered by subscriber 1"), 1);
    AURORE_CHECK_EQ(count(aurore::LogLevel::LOG_WARNING, "a subscriber of test.hooks_log threw"), 1); // once
    AURORE_CHECK_EQ(count(aurore::LogLevel::LOG_DEBUG, "a subscriber of test.hooks_log threw"), 1); // then quiet

    aurore::Logger::getLogEvent()->unsubscribe(sub);
    aurore::Logger::setLogLevel(before);
}

int main(int argc, char** argv)
{
    return aurore::test::runTests(argc, argv);
}
