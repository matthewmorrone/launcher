#include "model/app_removal.hpp"
#include "command_runner.hpp"

#include <cassert>
#include <iostream>

using Command = std::vector<std::string>;

int main()
{
    const std::string apps = "/usr/share/APPLaunch/applications/", launcher = "/usr/share/APPLaunch/bin/L";
    std::vector<Command> ran;
    std::string owners, files, trial_output;
    int trial = 0, removal = 0, query = 0;
    const app_removal::Run run = [&](const Command &command, std::string &output) {
        ran.push_back(command);
        if (command[0] == "dpkg-query") {
            output = command[1] == "-S" ? owners : files;
            return command[1] == "-S" ? query : 0;
        }
        if (command[2] == "dpkg") { output = trial_output; return trial; }
        return removal;
    };
    const auto check = [&](const std::string &file) { ran.clear(); return app_removal::check(file, launcher, run); };

    // Inside the launcher: nothing is run.
    assert(check("").package.empty() && ran.empty());
    // No owner, the launcher's package (by file or by name), several owners.
    query = 1;
    owners = "applaunch: " + launcher + "\ndpkg-query: no path found matching pattern " + apps + "claude.desktop\n";
    assert(check(apps + "claude.desktop").package.empty() && ran.size() == 1);
    query = 0;
    owners = "custom-launcher: " + launcher + "\ncustom-launcher: " + apps + "zclaw.desktop\n";
    assert(check(apps + "zclaw.desktop").package.empty() && ran.size() == 1);
    owners = "applaunch: " + apps + "zclaw.desktop\n";
    assert(check(apps + "zclaw.desktop").package.empty() && ran.size() == 1);
    owners = "one, two: " + apps + "x.desktop\n";
    assert(check(apps + "x.desktop").package.empty() && ran.size() == 1);
    // Another file whose name ends the same is not this app.
    owners = "other: /old" + apps + "flint.desktop\n";
    assert(check(apps + "flint.desktop").package.empty());

    // Its own package, with a second app in it.
    owners = "flint:arm64: " + apps + "flint.desktop\napplaunch: " + launcher + "\n";
    files = "/.\n/opt/flint/flint.desktop\n" + apps + "flint.desktop\n" + apps + "flint-web.desktop\n";
    auto result = check(apps + "flint.desktop");
    assert(result.package == "flint" && result.reason.empty());
    assert(result.also == Command{apps + "flint-web.desktop"});
    assert((ran[1] == Command{"sudo", "-n", "dpkg", "--no-act", "--remove", "flint"}));

    // Something needs it, or the trial fails in another way.
    trial = 1;
    trial_output = "dpkg: dependency problems prevent removal of flint:\n";
    result = check(apps + "flint.desktop");
    assert(result.package.empty() && result.reason.find("needs it") != std::string::npos);
    trial_output = "sudo: a password is required\n";
    assert(check(apps + "flint.desktop").package.empty());
    query = -1;
    assert(!check(apps + "flint.desktop").reason.empty() && ran.size() == 1);

    ran.clear();
    assert(app_removal::uninstall("flint", run).empty());
    assert(ran.size() == 1 && ran[0].back() == "flint" && ran[0][ran[0].size() - 2] == "--remove");
    removal = 1; assert(!app_removal::uninstall("flint", run).empty());
    removal = 2; assert(app_removal::uninstall("flint", run).find("Busy") == 0);
    ran.clear();
    for (const char *bad : {"", "a", "--purge", "a b", "Flint", "x;y"})
        assert(!app_removal::uninstall(bad, run).empty());
    assert(ran.empty());

    std::string output;
    assert(run_command_and_wait({"sh", "-c", "echo out; echo err >&2; echo $LC_ALL; exit 3"}, output) == 3);
    assert(output == "out\nerr\nC\n");
    assert(run_command_and_wait({"no-such-command-here"}, output) != 0);
    output.clear();
    assert(run_command_and_wait({"echo", "$HOME; ls"}, output) == 0 && output == "$HOME; ls\n");
    std::cout << "App removal: owners, protection, dependencies, errors and running commands passed\n";
}
