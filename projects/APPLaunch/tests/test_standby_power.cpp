#include "../main/ui/model/standby_power.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace {

std::string root;

void set_rail(const std::string &name, const std::string &value)
{
    mkdir((root + "/" + name).c_str(), 0755);
    std::ofstream(root + "/" + name + "/brightness") << value << '\n';
}

std::string rail(const std::string &name)
{
    std::ifstream in(root + "/" + name + "/brightness");
    std::string v;
    std::getline(in, v);
    return v;
}

bool exists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

struct FakeWifi {
    int blocked = 0;
    int calls = 0;
};

StandbyPower::Io make_io(FakeWifi &wifi)
{
    StandbyPower::Io io;
    io.leds_root = root;
    io.state_file = root + "/state";
    io.wifi_blocked = [&wifi] { return wifi.blocked; };
    io.set_wifi_blocked = [&wifi](bool b) { wifi.blocked = b ? 1 : 0; ++wifi.calls; return true; };
    return io;
}

void test_enter_and_leave_restore_everything()
{
    set_rail("grove_5v_out", "255");
    set_rail("ext_5v_out", "0");
    FakeWifi wifi;
    StandbyPower standby(make_io(wifi));

    assert(standby.enter());
    assert(!standby.enter());
    assert(rail("grove_5v_out") == "0");
    assert(rail("ext_5v_out") == "0");
    assert(wifi.blocked == 1);
    assert(exists(root + "/state"));

    standby.leave();
    assert(rail("grove_5v_out") == "255");
    assert(rail("ext_5v_out") == "0");   // was off, stays off
    assert(wifi.blocked == 0);
    assert(!exists(root + "/state"));
    standby.leave();                      // second leave is a no-op
    assert(wifi.calls == 2);
}

void test_wifi_already_off_stays_off()
{
    set_rail("grove_5v_out", "255");
    FakeWifi wifi;
    wifi.blocked = 1;
    StandbyPower standby(make_io(wifi));
    standby.enter();
    standby.leave();
    assert(wifi.blocked == 1);
    assert(wifi.calls == 0);
}

void test_recover_after_crash()
{
    set_rail("grove_5v_out", "255");
    FakeWifi wifi;
    {
        StandbyPower crashed(make_io(wifi));
        crashed.enter();   // process "dies" without leave()
    }
    assert(rail("grove_5v_out") == "0");
    assert(wifi.blocked == 1);

    StandbyPower next(make_io(wifi));
    next.recover();
    assert(rail("grove_5v_out") == "255");
    assert(wifi.blocked == 0);
    assert(!exists(root + "/state"));
    next.recover();                       // nothing left to do
    assert(wifi.blocked == 0);
}

void test_missing_rails_are_ignored()
{
    FakeWifi wifi;
    StandbyPower::Io io = make_io(wifi);
    io.rails = {"no_such_rail"};
    StandbyPower standby(io);
    assert(standby.enter());
    standby.leave();
    assert(!exists(root + "/no_such_rail"));
}

} // namespace

int main()
{
    char tmpl[] = "/tmp/standby_test_XXXXXX";
    root = mkdtemp(tmpl);
    test_enter_and_leave_restore_everything();
    test_wifi_already_off_stays_off();
    test_recover_after_crash();
    test_missing_rails_are_ignored();
    std::puts("test_standby_power: ok");
    return 0;
}
