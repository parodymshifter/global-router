// selftest_check.h -- the failure count and check() every self-test here reports with (Part 290, clone pass).
// Included once, inside `namespace selftest`, by selftest_helpers.h and by the analysis tools' self-tests. Not a
// standalone header: it uses the <iostream> and <string> of the file that includes it.
#pragma once

int failures = 0;

/// Prints one check's result and counts it when it failed.
inline void check(bool cond, const std::string &what) {
  std::cout << (cond ? "  ok   " : "  FAIL ") << what << "\n";
  if (!cond) {
    ++failures;
  }
}
