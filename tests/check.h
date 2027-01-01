#pragma once
#include <cstdio>

// Unlike assert, this also works in release builds and reports every failure.
inline int g_failures = 0;
#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);  \
            ++g_failures;                                                       \
        }                                                                       \
    } while (false)
