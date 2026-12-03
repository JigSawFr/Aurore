// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

// Application::hooks(): the same registry as aurore::hooks(), and what the hooks
// write to the Logger (module "hooks"). The hook shapes themselves are in tests/host.

#include <aurore.hpp>
#include <aurore/cadran/ui/cadran_modal.hpp>
#include <aurore/cadran/ui/hooks.hpp>
#include <aurore/core/cache_helper.hpp>
#include <aurore/core/hook_types.hpp>
#include <aurore/core/hooks.hpp>
#include <aurore/test/harness.hpp>

#include <algorithm>
#include <memory>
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

AURORE_TEST(logger_sinks_filter_by_level_and_module)
{
    const aurore::LogLevel before = aurore::Logger::getLogLevel();
    aurore::Logger::setLogLevel(aurore::LogLevel::LOG_ERROR);

    struct Line
    {
        aurore::LogLevel level;
        std::string module, text;
    };
    std::vector<Line> all, onlyCache;
    auto journal = aurore::Logger::addSink("journal", { aurore::LogLevel::LOG_VERBOSE, {} }, [&](aurore::Logger::TimePoint, aurore::LogLevel level, const std::string& module, const std::string& text)
        { all.push_back({ level, module, text }); });
    auto cache   = aurore::Logger::addSink("cache", { aurore::LogLevel::LOG_DEBUG, { "cache" } }, [&](aurore::Logger::TimePoint, aurore::LogLevel level, const std::string& module, const std::string& text)
          { onlyCache.push_back({ level, module, text }); });

    // The output stays at error level; the sinks have their own
    const auto names = aurore::Logger::getSinkNames();
    AURORE_CHECK(names.size() >= 2);
    AURORE_CHECK(aurore::Logger::isEnabled(aurore::LogLevel::LOG_VERBOSE));
    AURORE_CHECK(aurore::Logger::isEnabled(aurore::LogLevel::LOG_VERBOSE, "anything"));
    AURORE_CHECK(aurore::Logger::isEnabled(aurore::LogLevel::LOG_DEBUG, "cache"));

    all.clear();
    onlyCache.clear();
    aurore::Logger::verbose("cache: dropped {} entries", 3);
    aurore::Logger::debug("cache: warmed up");
    aurore::Logger::info("net: connected");
    aurore::Logger::debug("no module here");
    AURORE_LOG_DEBUG("cache: with the macro prefix");

    AURORE_CHECK_EQ(all.size(), 5u);
    AURORE_CHECK_EQ(all[0].module, "cache");
    AURORE_CHECK_EQ(all[0].text, "cache: dropped 3 entries");
    AURORE_CHECK_EQ(all[2].module, "net");
    AURORE_CHECK_EQ(all[3].module, "");
    AURORE_CHECK_EQ(all[4].module, "cache");
    // The cache sink: debug and up, its module only (not the verbose one, not "net", not the line without a module)
    AURORE_CHECK_EQ(onlyCache.size(), 2u);
    AURORE_CHECK(onlyCache[0].level == aurore::LogLevel::LOG_DEBUG);

    // Unplugged: nothing more, and the check says so
    journal.reset();
    cache.reset();
    all.clear();
    aurore::Logger::debug("cache: after");
    AURORE_CHECK_EQ(all.size(), 0u);
    AURORE_CHECK(!aurore::Logger::isEnabled(aurore::LogLevel::LOG_VERBOSE));
    AURORE_CHECK(!aurore::Logger::isEnabled(aurore::LogLevel::LOG_DEBUG, "cache"));
    AURORE_CHECK(aurore::Logger::isEnabled(aurore::LogLevel::LOG_ERROR));

    aurore::Logger::setLogLevel(before);
}

AURORE_TEST(logger_module_of_a_line)
{
    AURORE_CHECK_EQ(aurore::Logger::moduleOf("hooks: subscriber added"), "hooks");
    AURORE_CHECK_EQ(aurore::Logger::moduleOf("a/b/c.cpp:42 cache.disk: miss"), "cache.disk");
    AURORE_CHECK_EQ(aurore::Logger::moduleOf("Showing notification \"x\""), "");
    AURORE_CHECK_EQ(aurore::Logger::moduleOf("XML: bad"), "");
    AURORE_CHECK_EQ(aurore::Logger::moduleOf("sound:no space"), "");
    AURORE_CHECK_EQ(aurore::Logger::moduleOf(""), "");
}

AURORE_TEST(logger_sink_may_change_sinks_and_may_throw)
{
    const aurore::LogLevel before = aurore::Logger::getLogLevel();
    aurore::Logger::setLogLevel(aurore::LogLevel::LOG_ERROR);

    int thrown = 0, after = 0;
    aurore::HookToken inner;
    auto outer = aurore::Logger::addSink("outer", { aurore::LogLevel::LOG_INFO, {} }, [&](aurore::Logger::TimePoint, aurore::LogLevel, const std::string&, const std::string& text)
        {
            if (text == "plug")
                inner = aurore::Logger::addSink("inner", { aurore::LogLevel::LOG_INFO, {} }, [&](aurore::Logger::TimePoint, aurore::LogLevel, const std::string&, const std::string&)
                    { after++; });
            if (text == "throw")
            {
                thrown++;
                throw 1;
            } });
    aurore::Logger::info("plug"); // adds a sink from inside a sink: no deadlock
    aurore::Logger::info("throw"); // skipped; the other sink still gets it
    aurore::Logger::info("next");
    AURORE_CHECK_EQ(thrown, 1);
    AURORE_CHECK(after >= 2);

    aurore::Logger::setLogLevel(before);
}

namespace
{
struct Recorder : aurore::AudioPlayer
{
    std::vector<std::pair<aurore::Sound, float>> played;
    std::vector<aurore::Sound> loaded;
    bool load(aurore::Sound s) override
    {
        loaded.push_back(s);
        return true;
    }
    bool play(aurore::Sound s, float pitch) override
    {
        played.emplace_back(s, pitch);
        return true;
    }
};
} // namespace

AURORE_TEST(hooks_on_sound_replaces_or_mutes)
{
    aurore::test::Harness h;
    Recorder recorder;
    aurore::Application::setAudioPlayer(&recorder);
    AURORE_CHECK(!recorder.loaded.empty()); // the common sounds go to the new player

    auto* player = aurore::Application::getAudioPlayer();
    AURORE_CHECK(player == aurore::Application::getAudioPlayer()); // one object for the life of the app

    // No subscriber: the sound goes through as it is
    AURORE_CHECK(player->play(aurore::SOUND_CLICK, 1.5f));
    AURORE_CHECK_EQ(recorder.played.size(), 1u);
    AURORE_CHECK(recorder.played[0].first == aurore::SOUND_CLICK);

    {
        auto t = aurore::hooks().on_sound.subscribe([](aurore::Sound s, float pitch) -> std::optional<aurore::SoundChoice>
            {
                if (s == aurore::SOUND_FOCUS_ERROR)
                    return aurore::SoundChoice { aurore::SOUND_NONE, pitch }; // mute
                if (s == aurore::SOUND_CLICK)
                    return aurore::SoundChoice { aurore::SOUND_BACK, 0.5f }; // another sound, another pitch
                return std::nullopt; });
        recorder.played.clear();
        AURORE_CHECK(!player->play(aurore::SOUND_FOCUS_ERROR));
        AURORE_CHECK(player->play(aurore::SOUND_CLICK));
        AURORE_CHECK(player->play(aurore::SOUND_TOUCH, 1.25f));
        AURORE_CHECK_EQ(recorder.played.size(), 2u);
        AURORE_CHECK(recorder.played[0].first == aurore::SOUND_BACK);
        AURORE_CHECK_EQ(recorder.played[0].second, 0.5f);
        AURORE_CHECK(recorder.played[1].first == aurore::SOUND_TOUCH);
        AURORE_CHECK_EQ(recorder.played[1].second, 1.25f);
    }

    // The core's own sounds go through the hook too (a press the screen cannot use)
    int heard = 0;
    auto spy  = aurore::hooks().on_sound.subscribe([&](aurore::Sound, float) -> std::optional<aurore::SoundChoice>
        { heard++; return std::nullopt; });
    h.push(new Plain());
    h.settle();
    h.tap(aurore::BUTTON_DOWN);
    h.settle();
    AURORE_CHECK(heard >= 1);

    // The platform's player comes back
    spy.reset();
    aurore::Application::setAudioPlayer(nullptr);
    recorder.played.clear();
    player->play(aurore::SOUND_CLICK);
    AURORE_CHECK_EQ(recorder.played.size(), 0u);
}

AURORE_TEST(hooks_notice_sink_takes_a_notice)
{
    aurore::test::Harness h;
    h.push(new Plain());
    h.settle();

    // Nobody subscribed: a toast, and the announcer says it
    aurore::Application::notify("Saved");
    AURORE_CHECK_EQ(aurore::Application::getLastAnnouncement(), "Saved");

    std::vector<std::string> seen;
    auto t = aurore::hooks().notice_sink.subscribe([&](const aurore::Notice& n) -> std::optional<bool>
        {
            seen.push_back(n.text);
            if (n.text.starts_with("Quiet"))
                return true; // the app's bell has it
            return std::nullopt; });

    // Only watched: it goes on as a toast
    aurore::Application::notify("Loud");
    AURORE_CHECK_EQ(aurore::Application::getLastAnnouncement(), "Loud");

    // Taken: no toast, no announcement; the leading view is freed
    aurore::Application::notify("Quiet one", new aurore::Box(aurore::Axis::ROW));
    AURORE_CHECK_EQ(aurore::Application::getLastAnnouncement(), "Loud");
    h.settle();

    AURORE_CHECK_EQ(seen.size(), 2u);
    AURORE_CHECK_EQ(seen[1], "Quiet one");
}

namespace
{
// Remembers the metric it draws with, as a view of the core reads it
class Probe : public aurore::Box
{
  public:
    Probe()
        : Box(aurore::Axis::COLUMN)
    {
    }
    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style, aurore::FrameContext* ctx) override
    {
        seen       = style["aurore/shadow/width"];
        seenLength = style["aurore/button/corner_radius"];
        Box::draw(vg, x, y, width, height, style, ctx);
    }
    float seen       = -1;
    float seenLength = -1;
};

class Holder : public aurore::Activity
{
  public:
    Probe* outside     = new Probe();
    Probe* inside      = new Probe();
    Probe* nested      = new Probe();
    aurore::Box* group = new aurore::Box(aurore::Axis::COLUMN);
    aurore::View* createContentView() override
    {
        auto* root = new aurore::Box(aurore::Axis::COLUMN);
        group->addView(inside);
        group->addView(nested);
        root->addView(outside);
        root->addView(group);
        return root;
    }
};
} // namespace

AURORE_TEST(hooks_view_draw_wraps_each_view)
{
    aurore::test::Harness h;
    auto* holder = new Holder();
    h.push(holder);
    h.settle();

    auto& hk = aurore::hooks();
    AURORE_CHECK(!hk.view_draw_before.active());
    AURORE_CHECK(!hk.view_draw_after.active());

    std::vector<std::string> order;
    auto before = hk.view_draw_before.subscribe([&](aurore::View* v, aurore::FrameContext* ctx)
        {
            AURORE_CHECK(ctx != nullptr);
            if (v == holder->outside || v == holder->group)
                order.push_back(v == holder->group ? "before group" : "before outside"); });
    auto after  = hk.view_draw_after.subscribe([&](aurore::View* v, aurore::FrameContext*)
        {
            if (v == holder->outside || v == holder->group)
                order.push_back(v == holder->group ? "after group" : "after outside"); });
    h.step(1);
    // A view's own order, children inside the group
    AURORE_CHECK_EQ(order.size(), 4u);
    if (order.size() == 4)
    {
        AURORE_CHECK_EQ(order[0], "before outside");
        AURORE_CHECK_EQ(order[1], "after outside");
        AURORE_CHECK_EQ(order[2], "before group");
        AURORE_CHECK_EQ(order[3], "after group");
    }

    // Unplugged: nothing more, and nothing changed on screen
    before.reset();
    after.reset();
    order.clear();
    h.step(1);
    AURORE_CHECK(order.empty());
}

AURORE_TEST(style_override_covers_a_subtree)
{
    aurore::test::Harness h;
    auto* holder = new Holder();
    h.push(holder);
    h.step(1);

    const float shadow = aurore::getStyle()["aurore/shadow/width"];
    const float radius = aurore::getStyle()["aurore/button/corner_radius"];
    AURORE_CHECK_EQ(holder->inside->seen, shadow);
    AURORE_CHECK(!holder->group->hasStyleOverride());

    holder->group->setStyleOverride({ { "aurore/shadow/width", 11.0f }, { "aurore/button/corner_radius", 7.0f } });
    AURORE_CHECK(holder->group->hasStyleOverride());
    h.step(2);
    AURORE_CHECK_EQ(holder->outside->seen, shadow); // outside: as it was
    AURORE_CHECK_EQ(holder->inside->seen, 11.0f);
    AURORE_CHECK_EQ(holder->nested->seen, 11.0f);
    AURORE_CHECK_EQ(holder->inside->seenLength, 7.0f); // a length, at density 1

    // A nested override adds up: the inner one wins, the rest of the outer one stays
    holder->nested->setStyleOverride({ { "aurore/shadow/width", 3.0f } });
    h.step(2);
    AURORE_CHECK_EQ(holder->inside->seen, 11.0f);
    AURORE_CHECK_EQ(holder->nested->seen, 3.0f);
    AURORE_CHECK_EQ(holder->nested->seenLength, 7.0f);

    // A metric of the app changed meanwhile (the theme's overlay): followed
    aurore::getStyle().addMetric("aurore/shadow/feather", 5.0f);
    h.step(2);
    AURORE_CHECK_EQ(holder->nested->seen, 3.0f);

    // Density still applies to a length of an override
    aurore::setDensity(0.5f);
    h.step(2);
    AURORE_CHECK_EQ(holder->inside->seenLength, 3.5f);
    aurore::setDensity(aurore::DENSITY_COMFORTABLE);

    // Taken off: back to the app's
    holder->group->setStyleOverride({});
    holder->nested->setStyleOverride({});
    h.step(2);
    AURORE_CHECK(!holder->group->hasStyleOverride());
    AURORE_CHECK_EQ(holder->inside->seen, shadow);
    AURORE_CHECK_EQ(holder->nested->seen, shadow);
    AURORE_CHECK_EQ(holder->inside->seenLength, radius);
}

// Resources and translations

namespace
{
// A 2x3 PNG
const std::vector<unsigned char> TINY_PNG = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x03, 0x08, 0x06, 0x00, 0x00, 0x00, 0xb9, 0xea, 0xde, 0x81, 0x00, 0x00, 0x00, 0x11, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0, 0x1f, 0x84, 0x19, 0x30, 0x18, 0x00, 0xa1, 0x79, 0x0b, 0xf5, 0x4d, 0xc4, 0x9a, 0x07, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82
};

aurore::AssetBlob tinyPng()
{
    return std::make_shared<const std::vector<unsigned char>>(TINY_PNG);
}
} // namespace

AURORE_TEST(hooks_resolve_asset_serves_an_image)
{
    aurore::test::Harness h;
    auto& hook = aurore::hooks();

    // Nobody serves it: the core reads the path, which is not there
    std::vector<aurore::AssetRef> missing;
    auto watch = hook.asset_missing.subscribe([&](const aurore::AssetRef& ref)
        { missing.push_back(ref); });
    {
        aurore::Image image;
        image.setImageFromFile("/nonexistent/hook-test.png");
        AURORE_CHECK_EQ(image.getTexture(), 0);
    }
    AURORE_CHECK_EQ(missing.size(), 1u);
    AURORE_CHECK(missing[0].kind == aurore::AssetKind::IMAGE);
    AURORE_CHECK_EQ(missing[0].path, std::string("/nonexistent/hook-test.png"));

    // A subscriber serves it, only for its own path; the answer is cached
    int asked = 0;
    {
        auto serve = hook.resolve_asset.subscribe([&](const aurore::AssetRef& ref) -> std::optional<aurore::AssetBlob>
            {
                asked++;
                if (ref.kind == aurore::AssetKind::IMAGE && ref.path == "/nonexistent/served.png")
                    return tinyPng();
                return std::nullopt; });
        missing.clear();
        aurore::Image a;
        a.setImageFromFile("/nonexistent/served.png");
        AURORE_CHECK(a.getTexture() != 0);
        AURORE_CHECK_EQ(a.getOriginalImageWidth(), 2.0f);
        AURORE_CHECK_EQ(a.getOriginalImageHeight(), 3.0f);

        aurore::Image b; // from the cache: the subscriber is not asked again
        const int askedBefore = asked;
        b.setImageFromFile("/nonexistent/served.png");
        AURORE_CHECK_EQ(b.getTexture(), a.getTexture());
        AURORE_CHECK_EQ(asked, askedBefore);

        aurore::Image c; // not its path: the core reads it, and it is missing
        c.setImageFromFile("/nonexistent/other.png");
        AURORE_CHECK_EQ(c.getTexture(), 0);
        AURORE_CHECK_EQ(missing.size(), 1u);

        // Bytes that are not an image are not an answer
        auto junk = hook.resolve_asset.subscribe([](const aurore::AssetRef& ref) -> std::optional<aurore::AssetBlob>
            { return ref.path == "/nonexistent/junk.png" ? std::optional<aurore::AssetBlob>(std::make_shared<const std::vector<unsigned char>>(std::vector<unsigned char> { 1, 2, 3 })) : std::nullopt; });
        aurore::Image d;
        d.setImageFromFile("/nonexistent/junk.png");
        AURORE_CHECK_EQ(d.getTexture(), 0);
    }
    aurore::hooks().resolve_asset.decide(aurore::AssetRef {}); // unplugged: nobody left
    AURORE_CHECK(!aurore::hooks().resolve_asset.active());
}

AURORE_TEST(hooks_resolve_asset_serves_an_image_async)
{
    aurore::test::Harness h;
    auto serve = aurore::hooks().resolve_asset.subscribe([](const aurore::AssetRef& ref) -> std::optional<aurore::AssetBlob>
        { return ref.path == "/nonexistent/async.png" ? std::optional<aurore::AssetBlob>(tinyPng()) : std::nullopt; });
    aurore::Image image;
    image.setImageFromFileAsync("/nonexistent/async.png");
    AURORE_CHECK(image.getTexture() != 0); // served at once, nothing decoded off the thread
}

AURORE_TEST(hooks_cache_evict_keeps_an_entry)
{
    aurore::test::Harness h;
    auto& cache                  = aurore::TextureCache::instance();
    NVGcontext* vg               = aurore::Application::getNVGContext();
    const unsigned char pixel[4] = { 255, 255, 255, 255 };
    auto make                    = [&](const std::string& key)
    {
        int tex = nvgCreateImageRGBA(vg, 1, 1, 0, pixel);
        cache.addCache(key, tex);
        cache.removeCache(tex); // nothing shows it
        return tex;
    };

    cache.trimUnused();
    cache.setCapacity(2);
    std::vector<std::string> asked;
    auto keep = aurore::hooks().cache_evict.subscribe([&](const aurore::CacheEntryInfo& info) -> std::optional<bool>
        {
            asked.push_back(info.key);
            if (info.key == "logo")
                return false; // keep it
            return std::nullopt; });

    make("logo");
    make("a");
    make("b");
    make("c");
    // "logo" is the least recently used and survived: it was asked, and kept
    AURORE_CHECK(!asked.empty());
    AURORE_CHECK_EQ(asked.front(), std::string("logo"));
    AURORE_CHECK_EQ(cache.getCache("logo") > 0, true);
    AURORE_CHECK_EQ(cache.getCache("a"), 0);
    cache.removeCache(cache.getCache("logo")); // the hit just counted it

    keep.reset();
    cache.setCapacity(200);
    cache.trimUnused();
}

AURORE_TEST(hooks_translate_overrides_a_string)
{
    aurore::test::Harness h;
    const std::string plain = aurore::getStr("cadran/months/1");
    AURORE_CHECK(plain != "cadran/months/1");

    {
        auto t = aurore::hooks().translate.subscribe([](const std::string& key) -> std::optional<std::string>
            {
                if (key == "cadran/months/1")
                    return std::string("Janvier de l'app");
                if (key == "app/only")
                    return std::string("{} answers");
                return std::nullopt; });
        AURORE_CHECK(aurore::hooks().translate.active());
        AURORE_CHECK_EQ(aurore::hooks().translate.subscribers(), 1u);
        AURORE_CHECK_EQ(aurore::getStr("cadran/months/1"), std::string("Janvier de l'app"));
        AURORE_CHECK_EQ(aurore::getStr("cadran/months/2"), std::string("February")); // the catalogs, as before
        AURORE_CHECK_EQ(aurore::getStr("app/only", 42), std::string("42 answers")); // a key no catalog has, formatted
    }
    AURORE_CHECK_EQ(aurore::getStr("cadran/months/1"), plain); // unplugged
    AURORE_CHECK_EQ(aurore::getStr("app/only"), std::string("app/only"));
}

// Views and factories (lot 6)

namespace
{
// A button the app answers in place of the core's
class AppButton : public aurore::Button
{
  public:
    static aurore::View* create() { return new AppButton(); }
};

// A dialog the app answers in place of the core's
class AppDialog : public aurore::Dialog
{
  public:
    using aurore::Dialog::Dialog;
};
} // namespace

AURORE_TEST(hooks_view_factory_replaces_a_tag)
{
    aurore::test::Harness h;
    LogCapture log;

    // Nothing plugged: the register answers, as before
    std::unique_ptr<aurore::View> plain(aurore::Application::createView("aurore:Button"));
    AURORE_CHECK(plain != nullptr);
    AURORE_CHECK(dynamic_cast<AppButton*>(plain.get()) == nullptr);
    AURORE_CHECK(aurore::Application::createView("app:Nothing") == nullptr);

    std::vector<std::string> asked;
    {
        auto t = aurore::hooks().view_factory.subscribe([&](const std::string& tag) -> std::optional<aurore::View*>
            {
                asked.push_back(tag);
                if (tag == "aurore:Button" || tag == "app:Card")
                    return AppButton::create();
                return std::nullopt; });
        AURORE_CHECK(aurore::hooks().view_factory.active());

        std::unique_ptr<aurore::View> replaced(aurore::Application::createView("aurore:Button"));
        AURORE_CHECK(dynamic_cast<AppButton*>(replaced.get()) != nullptr);
        // A tag the register does not know, served by the factory
        std::unique_ptr<aurore::View> own(aurore::Application::createView("app:Card"));
        AURORE_CHECK(own != nullptr);
        // A tag the subscriber leaves alone: the register
        std::unique_ptr<aurore::View> label(aurore::Application::createView("aurore:Label"));
        AURORE_CHECK(dynamic_cast<aurore::Label*>(label.get()) != nullptr);
        // A view that builds itself from XML asks for its parts too
        for (const char* tag : { "aurore:Button", "app:Card", "aurore:Label" })
            AURORE_CHECK(std::find(asked.begin(), asked.end(), tag) != asked.end());

        // And from XML
        aurore::View* xml = aurore::View::createFromXMLString("<aurore:Box><aurore:Button/></aurore:Box>");
        auto* box         = dynamic_cast<aurore::Box*>(xml);
        AURORE_CHECK(box != nullptr);
        AURORE_CHECK(box && box->getChildren().size() == 1 && dynamic_cast<AppButton*>(box->getChildren()[0]) != nullptr);
        delete xml;
    }
    AURORE_CHECK(!aurore::hooks().view_factory.active());
    std::unique_ptr<aurore::View> after(aurore::Application::createView("aurore:Button"));
    AURORE_CHECK(dynamic_cast<AppButton*>(after.get()) == nullptr);

    // A null answer is a warning and the register makes the view
    {
        auto t = aurore::hooks().view_factory.subscribe([](const std::string&) -> std::optional<aurore::View*>
            { return static_cast<aurore::View*>(nullptr); });
        std::unique_ptr<aurore::View> v(aurore::Application::createView("aurore:Button"));
        AURORE_CHECK(v != nullptr);
    }
    AURORE_CHECK(log.count(aurore::LogLevel::LOG_WARNING, "answered a null view for \"aurore:Button\"") >= 1);
    AURORE_CHECK(log.count(aurore::LogLevel::LOG_VERBOSE, "made by a subscriber of the view_factory hook") >= 2);
    AURORE_CHECK(log.count(aurore::LogLevel::LOG_DEBUG, "\"app:Nothing\" is not in the register") >= 1);
}

AURORE_TEST(hooks_cadran_dialog_factory)
{
    aurore::test::Harness h;
    LogCapture log;
    auto& cadran_hooks = ui::hooks::get();

    aurore::Dialog* plain = cadran::make_dialog(new aurore::Box());
    AURORE_CHECK(plain != nullptr);
    AURORE_CHECK(dynamic_cast<AppDialog*>(plain) == nullptr);
    delete plain;

    int asked                   = 0;
    cadran_hooks.dialog_factory = [&](aurore::Box* content) -> aurore::Dialog*
    {
        asked++;
        return new AppDialog(content);
    };
    aurore::Dialog* made = cadran::make_dialog(new aurore::Box());
    AURORE_CHECK(dynamic_cast<AppDialog*>(made) != nullptr);
    AURORE_CHECK_EQ(asked, 1);
    delete made;

    // A factory that answers nothing: Aurore's dialog and a warning
    cadran_hooks.dialog_factory = [](aurore::Box*) -> aurore::Dialog*
    { return nullptr; };
    aurore::Dialog* fallback = cadran::make_dialog(new aurore::Box());
    AURORE_CHECK(fallback != nullptr);
    AURORE_CHECK(dynamic_cast<AppDialog*>(fallback) == nullptr);
    delete fallback;
    AURORE_CHECK_EQ(log.count(aurore::LogLevel::LOG_WARNING, "dialog_factory answered no dialog"), 1);

    cadran_hooks.dialog_factory = nullptr;
}
