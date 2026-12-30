// pd39_selftest.h -- pd39route's self-test (./pd39route --selftest): every test, then selftest::run().
// Part of pd39route.cpp, split out of it in R3 of the 2026-11-24 code review (HISTORY_COST_SWEEP.md Part 216): it is
// included once, at its old place near the end of pd39route.cpp, and is not a standalone header -- it uses the code
// above that point. pd39route still builds with its one-line g++ command; the routes are unchanged.
#pragma once

// ---------------------------------------------------------------------------
// Self test
// ---------------------------------------------------------------------------

namespace selftest {

#include "pd39_selftest1.h"
#include "pd39_selftest2.h"
#include "pd39_selftest3.h"
#include "pd39_selftest4.h"
#include "pd39_selftest5.h"
#include "pd39_selftest6.h"
#include "pd39_selftest7.h"
#include "pd39_selftest8.h"
#include "pd39_selftest9.h"
#include "pd39_selftest10.h"
#include "pd39_selftest11.h"
#include "pd39_selftest12.h"
#include "pd39_selftest14.h" // Part 289
#include "pd39_selftest15.h" // Part 321
#include "pd39_selftest13.h"

} // namespace selftest
