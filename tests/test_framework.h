// Minimal self-contained unit test framework (no external dependency).
//
//   TEST_CASE(Name) { CHECK(x); CHECK_EQ(a, b); CHECK_NEAR(a, b, eps); CHECK_STR(a, b); }
//
// Run all: FPSHayaviteTests.exe        Run matching: FPSHayaviteTests.exe <substring>
#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace t {

struct Case {
    const char* name;
    void (*fn)();
};

inline std::vector<Case>& Registry()
{
    static std::vector<Case> cases;
    return cases;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { Registry().push_back({ name, fn }); }
};

inline int& FailuresInCase()
{
    static int n = 0;
    return n;
}

inline void Fail(const char* file, int line, const std::string& msg)
{
    const char* slash = strrchr(file, '\\');
    std::printf("    %s(%d): %s\n", slash ? slash + 1 : file, line, msg.c_str());
    FailuresInCase()++;
}

template <typename T>
std::string ToStr(const T& v)
{
    if constexpr (std::is_same_v<T, std::string>) return "\"" + v + "\"";
    else if constexpr (std::is_convertible_v<T, const char*>) return v ? "\"" + std::string(v) + "\"" : "null";
    else if constexpr (std::is_same_v<T, bool>) return v ? "true" : "false";
    else if constexpr (std::is_enum_v<T>) return std::to_string((long long)v);
    else if constexpr (std::is_arithmetic_v<T>) return std::to_string(v);
    else return "?";
}

} // namespace t

#define TEST_CASE(name)                                         \
    static void name();                                         \
    static t::Registrar name##_registrar(#name, name);          \
    static void name()

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) t::Fail(__FILE__, __LINE__, "CHECK(" #cond ") failed"); \
    } while (0)

#define CHECK_EQ(actual, expected)                                                             \
    do {                                                                                       \
        const auto _a = (actual);                                                              \
        const auto _e = (expected);                                                            \
        if (!(_a == _e))                                                                       \
            t::Fail(__FILE__, __LINE__,                                                        \
                    std::string(#actual " == " #expected ": got ") + t::ToStr(_a) + ", want " + \
                        t::ToStr(_e));                                                         \
    } while (0)

#define CHECK_NEAR(actual, expected, eps)                                                       \
    do {                                                                                        \
        const double _a = (double)(actual);                                                     \
        const double _e = (double)(expected);                                                   \
        if (std::fabs(_a - _e) > (eps))                                                         \
            t::Fail(__FILE__, __LINE__,                                                         \
                    std::string(#actual " ~= " #expected ": got ") + std::to_string(_a) +       \
                        ", want " + std::to_string(_e));                                        \
    } while (0)

#define CHECK_STR(actual, expected)                                                          \
    do {                                                                                     \
        const std::string _a = (actual);                                                     \
        const std::string _e = (expected);                                                   \
        if (_a != _e)                                                                        \
            t::Fail(__FILE__, __LINE__,                                                      \
                    std::string(#actual ": got \"") + _a + "\", want \"" + _e + "\"");       \
    } while (0)
