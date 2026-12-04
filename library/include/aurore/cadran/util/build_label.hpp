// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: GPL-3.0-or-later

// The short text of the header's build tag, from the app's version and commit
// hooks. The whole commit text ("RC #653 · e32f1a2") is for About; the header
// has room for a few characters.
#pragma once

#include <string>

namespace cadran::util
{
/// A release: its version ("1.4.0"). A release candidate ("RC #653 · e32f1a2"
/// in `commit`): "RC 653". Any other build: its version.
inline std::string build_label(const std::string& version, const std::string& commit, bool release)
{
    constexpr const char* RC = "RC #";
    if (!release && commit.rfind(RC, 0) == 0)
    {
        size_t end = commit.find(' ', 4);
        if (end == std::string::npos)
            end = commit.size();
        if (end > 4)
            return "RC " + commit.substr(4, end - 4);
    }
    return version;
}
} // namespace cadran::util
