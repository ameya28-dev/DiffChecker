#ifndef DIFFCHECKER_TESTS_CHECK_HPP
#define DIFFCHECKER_TESTS_CHECK_HPP

// Plain checks with no test framework, so the project has no dependencies.
#include <cstdio>

inline int checkFailures = 0;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            std::printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
            ++checkFailures;                                                    \
        }                                                                       \
    } while (false)

// The exit code for main.
inline int reportChecks() {
    if (checkFailures == 0) {
        std::puts("All tests passed");
    }
    return checkFailures == 0 ? 0 : 1;
}

#endif // DIFFCHECKER_TESTS_CHECK_HPP
