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

namespace
{
class Plain : public aurore::Activity
{
  public:
    aurore::View* createContentView() override { return new aurore::Box(aurore::Axis::COLUMN); }
};
} // namespace

AURORE_TEST(hooks_activity_lifecycle)
{
    aurore::test::Harness h;
    auto& hk = aurore::hooks();

    std::vector<std::string> seen;
    aurore::Activity* first = nullptr;
    auto name               = [&](aurore::Activity* a)
    { return a == first ? "first" : "second"; };
    auto t1 = hk.activity_pushed.subscribe([&](aurore::Activity* a)
        { seen.push_back(std::string("pushed ") + name(a)); });
    auto t2 = hk.activity_popped.subscribe([&](aurore::Activity* a)
        { seen.push_back(std::string("popped ") + name(a)); });
    auto t3 = hk.activity_shown.subscribe([&](aurore::Activity* a)
        { seen.push_back(std::string("shown ") + name(a)); });
    auto t4 = hk.activity_hidden.subscribe([&](aurore::Activity* a)
        { seen.push_back(std::string("hidden ") + name(a)); });

    first = new Plain();
    h.push(first);
    h.push(new Plain());
    h.settle();
    aurore::Application::popActivity(aurore::TransitionAnimation::NONE);
    h.settle();

    const std::vector<std::string> expected = {
        "pushed first", "shown first",
        "pushed second", "hidden first", "shown second",
        "hidden second", "shown first", "popped second"
    };
    AURORE_CHECK_EQ(seen.size(), expected.size());
    for (size_t i = 0; i < expected.size() && i < seen.size(); i++)
        AURORE_CHECK_EQ(seen[i], expected[i]);
}

AURORE_TEST(hooks_frames_and_screen_rest)
{
    aurore::test::Harness h;
    auto& hk = aurore::hooks();
    h.push(new Plain());
    h.settle();

    int begins = 0, ends = 0;
    bool ordered = true;
    auto b       = hk.frame_begin.subscribe([&]
        { ordered = ordered && begins == ends; begins++; });
    auto e       = hk.frame_end.subscribe([&]
        { ends++; ordered = ordered && begins == ends; });
    aurore::Application::requestRedraw();
    h.step(3);
    AURORE_CHECK(begins >= 1);
    AURORE_CHECK_EQ(begins, ends);
    AURORE_CHECK(ordered);

    // Nobody subscribed: the hooks stay inactive
    b.reset();
    e.reset();
    AURORE_CHECK(!hk.frame_begin.active());
    AURORE_CHECK(!hk.frame_end.active());

    std::vector<aurore::SystemState> states;
    auto s = hk.system_state.subscribe([&](aurore::SystemState st)
        { states.push_back(st); });
    aurore::Application::getWindowFocusChangedEvent()->fire(false);
    aurore::Application::getWindowFocusChangedEvent()->fire(true);
    AURORE_CHECK_EQ(states.size(), 2u);
    if (states.size() == 2)
    {
        AURORE_CHECK(states[0] == aurore::SystemState::FOCUS_LOST);
        AURORE_CHECK(states[1] == aurore::SystemState::FOCUS_GAINED);
    }
}
