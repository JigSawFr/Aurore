// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

// Two fixes taken from fork work after the 2026-10 analysis (see workbench,
// plans/aurore/etude-reprises-2026-11-29.md, N1 and N2): the image cache keeps
// to its capacity, and an action whose listener edits the actions of its own
// view does not make the dispatch read freed memory; a log file with a limit
// (N8) stops writing debug lines past it.

#include <aurore.hpp>
#include <aurore/core/cache_helper.hpp>
#include <aurore/test/harness.hpp>

#include <cstdio>
#include <string>

using aurore::test::Harness;

namespace
{

int newImage(NVGcontext* vg)
{
    const unsigned char pixel[4] = { 255, 255, 255, 255 };
    return nvgCreateImageRGBA(vg, 1, 1, 0, pixel);
}

} // namespace

AURORE_TEST(cache_keeps_to_its_capacity)
{
    Harness harness;
    NVGcontext* vg = aurore::Application::getNVGContext();

    aurore::LRUCache<std::string, int> cache(3, 0);
    for (int i = 0; i < 8; i++)
    {
        int tex = newImage(vg);
        AURORE_CHECK(tex != 0);
        cache.set("key" + std::to_string(i), tex);
        cache.remove(tex); // nothing holds it: it may be freed
        AURORE_CHECK(cache.getSize() <= 3);
    }
    AURORE_CHECK_EQ((int)cache.getSize(), 3);

    // Held entries are never freed, the others make room
    aurore::LRUCache<std::string, int> held(2, 0);
    int a = newImage(vg), b = newImage(vg), c = newImage(vg);
    held.set("a", a);
    held.set("b", b);
    held.remove(b);
    held.set("c", c);
    AURORE_CHECK_EQ(held.get("a"), a);
    AURORE_CHECK_EQ(held.get("b"), 0); // freed
    AURORE_CHECK_EQ(held.get("c"), c);
}

AURORE_TEST(set_capacity_is_the_capacity)
{
    Harness harness;
    NVGcontext* vg = aurore::Application::getNVGContext();

    aurore::LRUCache<std::string, int> cache(10, 0);
    for (int i = 0; i < 6; i++)
    {
        int tex = newImage(vg);
        cache.set("key" + std::to_string(i), tex);
        cache.remove(tex);
    }
    cache.setCapacity(2);
    AURORE_CHECK_EQ((int)cache.getSize(), 2);
}

AURORE_TEST(action_listener_may_edit_its_view_actions)
{
    Harness harness;
    auto* box = new aurore::Box();
    box->setFocusable(true);
    harness.push(new aurore::Activity(box));

    int calls = 0;
    box->registerAction("test", aurore::BUTTON_X, [&](aurore::View* view)
        {
            calls++;
            // Enough new actions for the list to move in memory
            for (int i = 0; i < 64; i++)
                view->registerAction("more", aurore::BUTTON_Y, [](aurore::View*)
                    { return true; });
            return true; });

    aurore::Application::giveFocus(box);
    harness.tap(aurore::BUTTON_X);
    harness.step(2);
    AURORE_CHECK_EQ(calls, 1);
}

AURORE_TEST(log_file_stops_at_its_limit)
{
    std::FILE* file = std::tmpfile();
    AURORE_CHECK(file != nullptr);
    if (!file)
        return;
    const aurore::LogLevel level = aurore::Logger::getLogLevel();
    aurore::Logger::setLogLevel(aurore::LogLevel::LOG_DEBUG);
    aurore::Logger::setLogOutput(file);
    aurore::Logger::setLogFileLimit(4096);

    for (int i = 0; i < 5000; i++)
        aurore::Logger::debug("a debug line, number {}", i);
    aurore::Logger::error("a failure after the limit");

    std::fflush(file);
    long size = std::ftell(file);
    // Unbounded it would be some 250 KB; up to 256 lines pass the limit
    AURORE_CHECK(size > 4096 && size < 4096 + 256 * 100);
    std::rewind(file);
    std::string content(size, '\0');
    AURORE_CHECK_EQ((long)std::fread(content.data(), 1, content.size(), file), size);
    AURORE_CHECK(content.find("only warnings and errors follow") != std::string::npos);
    AURORE_CHECK(content.find("a failure after the limit") != std::string::npos);
    AURORE_CHECK(content.find("number 4999") == std::string::npos);

    aurore::Logger::setLogFileLimit(0);
    aurore::Logger::setLogOutput(stdout);
    aurore::Logger::setLogLevel(level);
    std::fclose(file);
}

int main(int argc, char** argv)
{
    return aurore::test::runTests(argc, argv);
}
