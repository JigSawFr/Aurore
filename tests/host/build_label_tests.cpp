// SPDX-FileCopyrightText: 2026 JigSawFr
// SPDX-License-Identifier: Apache-2.0

// Host tests for cadran/util/build_label.hpp: the header's build tag says a
// release's version, "RC 653" for a release candidate and the version for any
// other build, never the commit.
#include "check.h"

#include <aurore/cadran/util/build_label.hpp>

using cadran::util::build_label;

int main()
{
    CHECK(build_label("1.4.0", "", true) == "1.4.0");
    CHECK(build_label("1.4.0", "RC #653 · e32f1a2", false) == "RC 653");
    CHECK(build_label("1.4.0", "RC #653", false) == "RC 653");
    CHECK(build_label("1.4.0", "e32f1a2", false) == "1.4.0");
    CHECK(build_label("1.4.0", "", false) == "1.4.0");
    // A release is its version, whatever the commit says
    CHECK(build_label("1.4.0", "RC #653 · e32f1a2", true) == "1.4.0");
    // No number after "RC #": the version
    CHECK(build_label("1.4.0", "RC # ·", false) == "1.4.0");
    return CHECK_DONE("build_label tests passed");
}
