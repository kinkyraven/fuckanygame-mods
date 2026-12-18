// The whole test harness: CHECK and CHECK_EQ record a failure and carry on,
// RUN counts a test function, and main returns check::report().
#pragma once

#include <iostream>

namespace check {

inline int tests = 0;
inline int checks = 0;
inline int failures = 0;

inline void fail(const char* what, const char* file, int line) {
    ++failures;
    std::cout << "FAIL " << file << ':' << line << ": " << what << '\n';
}

template <class Got, class Want>
void equal(const Got& got, const Want& want, const char* what, const char* file, int line) {
    ++checks;
    if (got == want) return;
    fail(what, file, line);
    std::cout << "  got:  " << got << "\n  want: " << want << '\n';
}

inline int report(const char* name) {
    std::cout << name << ": " << tests << " tests, " << checks << " checks, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}

}  // namespace check

#define CHECK(condition)                                                \
    do {                                                                \
        ++check::checks;                                                \
        if (!(condition)) check::fail(#condition, __FILE__, __LINE__);  \
    } while (0)

#define CHECK_EQ(got, want) check::equal((got), (want), #got " == " #want, __FILE__, __LINE__)

#define RUN(test)       \
    do {                \
        ++check::tests; \
        test();         \
    } while (0)
