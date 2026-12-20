#include "test_framework.h"

int main(int argc, char** argv)
{
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0, failed = 0;
    for (const auto& c : t::Registry()) {
        if (filter && !strstr(c.name, filter)) continue;
        t::FailuresInCase() = 0;
        c.fn();
        run++;
        if (t::FailuresInCase() == 0) {
            std::printf("[  OK  ] %s\n", c.name);
        } else {
            std::printf("[ FAIL ] %s\n", c.name);
            failed++;
        }
    }
    std::printf("\n%d test case(s), %d failed\n", run, failed);
    return failed == 0 && run > 0 ? 0 : 1;
}
