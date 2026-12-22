#include "model/remote_setting.hpp"

#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed: %s (line %d)\n", #x, __LINE__); std::exit(1); } } while (0)

int main()
{
    remote_setting::Setting s;
    CHECK(remote_setting::parse("dark_time 30", s) && s.key == "dark_time" && s.value == 30);
    CHECK(remote_setting::parse("lock_time 0", s) && s.key == "lock_time" && s.value == 0);
    CHECK(remote_setting::parse("brightness 70", s) && s.value == 70);
    CHECK(remote_setting::parse("home_columns 1", s) && s.value == 1);

    // Refused input must leave the previous result alone.
    for (const char *bad : {"", "dark_time", "dark_time ", "dark_time 31", "dark_time -10", "dark_time 30x",
                            "dark_time 30 ", "dark_time  30", "brightness 0", "brightness 5", "brightness 110",
                            "brightness 99999999999", "home_columns 2", "volume 50", "app_Python 1", " 30"}) {
        CHECK(!remote_setting::parse(bad, s));
        CHECK(s.key == "home_columns" && s.value == 1);
    }
    return 0;
}
