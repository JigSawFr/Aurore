// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

// Application::hooks(): the same registry as aurore::hooks(), and what the hooks
// write to the Logger (module "hooks"). The hook shapes themselves are in tests/host.

#include <aurore.hpp>
#include <aurore/core/hook_types.hpp>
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

// Input, navigation and focus hooks (lot 2)

namespace
{
// A screen with a focusable box that counts its A presses
class Pressable : public aurore::Activity
{
  public:
    aurore::Box* box = nullptr;
    int presses      = 0;
    aurore::View* createContentView() override
    {
        this->box = new aurore::Box();
        this->box->setFocusable(true);
        this->box->registerAction("press", aurore::BUTTON_A, [this](aurore::View*)
            { this->presses++; return true; });
        return this->box;
    }
};

// The log lines written while the object lives
struct LogCapture
{
    aurore::LogLevel before = aurore::Logger::getLogLevel();
    std::vector<std::pair<aurore::LogLevel, std::string>> lines;
    decltype(aurore::Logger::getLogEvent()->subscribe(nullptr)) sub;
    LogCapture()
    {
        aurore::Logger::setLogLevel(aurore::LogLevel::LOG_VERBOSE);
        aurore::hooks();
        sub = aurore::Logger::getLogEvent()->subscribe([this](aurore::Logger::TimePoint, aurore::LogLevel level, std::string line)
            { lines.emplace_back(level, std::move(line)); });
    }
    ~LogCapture()
    {
        aurore::Logger::getLogEvent()->unsubscribe(sub);
        aurore::Logger::setLogLevel(before);
    }
    int count(aurore::LogLevel level, const std::string& needle) const
    {
        int n = 0;
        for (auto& [l, s] : lines)
            n += l == level && s.find(needle) != std::string::npos;
        return n;
    }
};
} // namespace

AURORE_TEST(hooks_input_filter_consumes)
{
    aurore::test::Harness h;
    LogCapture log;
    auto& hk = aurore::hooks();
    auto* p  = new Pressable();
    h.push(p);
    aurore::Application::giveFocus(p->box);
    h.step(2);

    // Nobody subscribed: the press reaches the action
    AURORE_CHECK(!hk.input_filter.active());
    h.tap(aurore::BUTTON_A);
    AURORE_CHECK_EQ(p->presses, 1);

    // A filter that consumes A (and sees what was pressed)
    std::vector<aurore::InputEvent> seen;
    auto t = hk.input_filter.subscribe([&](const aurore::InputEvent& e) -> std::optional<bool>
        {
            seen.push_back(e);
            if (e.kind == aurore::InputEvent::Kind::BUTTON && e.button == aurore::BUTTON_A)
                return true;
            return std::nullopt; });
    h.tap(aurore::BUTTON_A);
    AURORE_CHECK_EQ(p->presses, 1); // consumed
    AURORE_CHECK(!seen.empty());
    if (!seen.empty())
    {
        AURORE_CHECK(seen[0].kind == aurore::InputEvent::Kind::BUTTON);
        AURORE_CHECK(seen[0].button == aurore::BUTTON_A);
        AURORE_CHECK(!seen[0].repeating);
    }
    AURORE_CHECK(log.count(aurore::LogLevel::LOG_DEBUG, "Input consumed by the app's filter: button") >= 1);

    // Passing on (nullopt) lets the press through, then unplugging does too
    seen.clear();
    h.tap(aurore::BUTTON_X);
    AURORE_CHECK(!seen.empty());
    t.reset();
    h.tap(aurore::BUTTON_A);
    AURORE_CHECK_EQ(p->presses, 2);

    // A key bound to an action of its own goes through the filter too
    int keys = 0;
    auto k   = hk.input_filter.subscribe([&](const aurore::InputEvent& e) -> std::optional<bool>
        {
            if (e.kind == aurore::InputEvent::Kind::KEY)
                keys++;
            return true; });
    aurore::Application::onKeyboardPressed(aurore::AuroreKeyCombination(aurore::AURORE_KBD_KEY_F5), false);
    AURORE_CHECK_EQ(keys, 1);
}

AURORE_TEST(hooks_can_leave_keeps_a_screen)
{
    aurore::test::Harness h;
    LogCapture log;
    auto& hk                 = aurore::hooks();
    aurore::Activity* first  = new Pressable();
    aurore::Activity* second = new Pressable();
    h.push(first);
    h.push(second);
    h.settle();

    bool allow = false;
    std::vector<aurore::Navigation> asked;
    auto t = hk.can_leave.subscribe([&](const aurore::Navigation& n) -> std::optional<bool>
        {
            asked.push_back(n);
            return allow; });

    bool called = false;
    AURORE_CHECK(!aurore::Application::popActivity(aurore::TransitionAnimation::NONE, [&]
        { called = true; }));
    h.settle();
    AURORE_CHECK(!called);
    AURORE_CHECK_EQ(aurore::Application::getActivitiesStack().size(), 2u);
    AURORE_CHECK_EQ(asked.size(), 1u);
    if (!asked.empty())
    {
        AURORE_CHECK(asked[0].kind == aurore::NavigationKind::POP);
        AURORE_CHECK(asked[0].from == second);
        AURORE_CHECK(asked[0].to == first);
    }
    AURORE_CHECK_EQ(log.count(aurore::LogLevel::LOG_DEBUG, "Pop refused by the app"), 1);

    // The refused pop left inputs and focus alone: the screen still answers
    AURORE_CHECK(h.top() == second);

    allow = true;
    AURORE_CHECK(aurore::Application::popActivity(aurore::TransitionAnimation::NONE, [&]
        { called = true; }));
    h.settle();
    AURORE_CHECK(called);
    AURORE_CHECK_EQ(aurore::Application::getActivitiesStack().size(), 1u);

    // No answer lets it go (here the last screen stays anyway: never popped)
    t.reset();
    AURORE_CHECK(!hk.can_leave.active());
}

AURORE_TEST(hooks_transition_replaces_the_animation)
{
    aurore::test::Harness h;
    LogCapture log;
    auto& hk                = aurore::hooks();
    aurore::Activity* first = new Pressable();
    h.push(first);
    h.settle();

    std::vector<aurore::NavigationKind> kinds;
    std::vector<aurore::TransitionAnimation> asked;
    auto t = hk.transition.subscribe([&](const aurore::Navigation& n) -> std::optional<aurore::TransitionAnimation>
        {
            kinds.push_back(n.kind);
            asked.push_back(n.animation);
            return aurore::TransitionAnimation::NONE; });

    // A fade replaced by none: the new screen is on top, inputs free, at once
    aurore::Activity* second = new Pressable();
    aurore::Application::pushActivity(second, aurore::TransitionAnimation::FADE);
    h.step(1);
    AURORE_CHECK_EQ(aurore::Application::getActivitiesStack().size(), 2u);
    AURORE_CHECK(!aurore::Application::isInputBlocks());
    AURORE_CHECK(aurore::Application::popActivity(aurore::TransitionAnimation::FADE));
    h.settle();
    aurore::Application::replaceActivity(new Pressable(), aurore::TransitionAnimation::FADE);
    h.settle();

    AURORE_CHECK_EQ(kinds.size(), 3u);
    if (kinds.size() == 3)
    {
        AURORE_CHECK(kinds[0] == aurore::NavigationKind::PUSH);
        AURORE_CHECK(kinds[1] == aurore::NavigationKind::POP);
        AURORE_CHECK(kinds[2] == aurore::NavigationKind::REPLACE); // one question, not two
        for (auto a : asked)
            AURORE_CHECK(a == aurore::TransitionAnimation::FADE);
    }
    AURORE_CHECK_EQ(log.count(aurore::LogLevel::LOG_DEBUG, "the app replaces animation"), 3);
    AURORE_CHECK_EQ(aurore::Application::getActivitiesStack().size(), 1u);
}

AURORE_TEST(hooks_focus_changed_and_highlight_painter)
{
    aurore::test::Harness h;
    auto& hk = aurore::hooks();
    auto* p  = new Pressable();
    h.push(p);
    h.step(2);

    std::vector<std::pair<aurore::View*, aurore::View*>> moves;
    auto t               = hk.focus_changed.subscribe([&](aurore::View* from, aurore::View* to)
        { moves.emplace_back(from, to); });
    aurore::View* before = aurore::Application::getCurrentFocus();
    aurore::Application::giveFocus(p->box);
    if (before != p->box)
    {
        AURORE_CHECK_EQ(moves.size(), 1u);
        if (!moves.empty())
        {
            AURORE_CHECK(moves[0].first == before);
            AURORE_CHECK(moves[0].second == p->box);
        }
    }
    // Same view again: not a change
    const size_t n = moves.size();
    aurore::Application::giveFocus(p->box);
    AURORE_CHECK_EQ(moves.size(), n);

    // The painter is asked while the highlight is drawn (gamepad input)
    aurore::Application::setHighlightIdleFade(false);
    int painted               = 0;
    aurore::View* paintedView = nullptr;
    auto g                    = hk.highlight_painter.subscribe([&](aurore::View* v, aurore::FrameContext*) -> std::optional<bool>
        {
            painted++;
            paintedView = v;
            return true; });
    aurore::Application::requestRedraw();
    h.step(3);
    AURORE_CHECK(painted >= 1);
    AURORE_CHECK(paintedView == p->box);

    // Not answering keeps the core's highlight: still asked, still drawn
    g.reset();
    AURORE_CHECK(!hk.highlight_painter.active());
}
