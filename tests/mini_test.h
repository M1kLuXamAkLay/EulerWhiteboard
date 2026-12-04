// Минимальный тест-фреймворк: без зависимостей, без сети, без порядка запуска.
#pragma once

#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

namespace mt {

struct Case {
    const char* name;
    void (*fn)();
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

inline int& failureCount() {
    static int failures = 0;
    return failures;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back(Case{name, fn}); }
};

template <typename T>
std::string show(const T& value) {
    if constexpr (std::is_arithmetic_v<T>) {
        return std::to_string(value);
    } else {
        (void)value;
        return std::string("<value>");
    }
}

inline std::string show(const std::string& value) { return value.empty() ? "<empty str>" : value; }
inline std::string show(const char* value) { return value ? std::string(value) : std::string("(null)"); }

inline void fail(const char* expr, const std::string& detail, const char* file, int line) {
    ++failureCount();
    std::printf("  FAIL %s:%d\n    %s\n    %s\n", file, line, expr, detail.c_str());
}

inline int runAll() {
    int failedCases = 0;
    for (const Case& testCase : registry()) {
        const int before = failureCount();
        testCase.fn();
        const bool ok = failureCount() == before;
        if (!ok) ++failedCases;
        std::printf("%s  %s\n", ok ? "[ ok ]" : "[FAIL]", testCase.name);
    }
    std::printf("\n%d case(s), %d assertion failure(s)\n",
                static_cast<int>(registry().size()), failureCount());
    return failedCases == 0 ? 0 : 1;
}

} // namespace mt

#define MT_CAT2(a, b) a##b
#define MT_CAT(a, b) MT_CAT2(a, b)

#define TEST(name)                                                       \
    static void name();                                                  \
    static ::mt::Registrar MT_CAT(mt_reg_, name)(#name, &name);          \
    static void name()

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) ::mt::fail(#cond, "condition is false", __FILE__, __LINE__); \
    } while (0)

#define CHECK_EQ(actual, expected)                                       \
    do {                                                                 \
        const auto mt_a = (actual);                                      \
        const auto mt_b = (expected);                                    \
        if (!(mt_a == mt_b))                                             \
            ::mt::fail(#actual " == " #expected,                         \
                       ::mt::show(mt_a) + " != " + ::mt::show(mt_b),     \
                       __FILE__, __LINE__);                              \
    } while (0)
