#pragma once

#include <algorithm>
#include <cctype>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

// Finds out whether an app can be uninstalled, and does it. Both wait for the
// commands they run, so they belong on a background thread.
namespace app_removal {

// Runs a command (no shell) and returns its exit code, or -1 if it did not run.
using Run = std::function<int(const std::vector<std::string> &command, std::string &output)>;

struct Check {
    std::string package;           // empty if the app can only be hidden
    std::string reason;            // why it can only be hidden
    std::vector<std::string> also; // app files that would go with it
};

inline bool valid_package(const std::string &name)
{
    return name.size() >= 2 && std::isalnum(static_cast<unsigned char>(name[0])) &&
        std::all_of(name.begin(), name.end(), [](unsigned char c) {
            return std::islower(c) || std::isdigit(c) || c == '+' || c == '-' || c == '.';
        });
}

// The one package that owns `path` in the output of "dpkg-query -S".
inline std::string owner_of(const std::string &output, const std::string &path)
{
    std::istringstream lines(output);
    std::string line;
    const std::string ending = ": " + path;
    while (std::getline(lines, line)) {
        if (line.size() <= ending.size() ||
            line.compare(line.size() - ending.size(), ending.size(), ending) != 0) continue;
        std::string name = line.substr(0, line.size() - ending.size());
        name = name.substr(0, name.find(':')); // "name:arm64"
        if (valid_package(name)) return name;
    }
    return {};
}

// `file` is the app's .desktop file, empty for apps inside the launcher;
// `launcher` is the launcher's own program file.
inline Check check(const std::string &file, const std::string &launcher, const Run &run)
{
    Check result;
    if (file.empty()) {
        result.reason = "Built in, so it can only be hidden";
        return result;
    }
    std::string output;
    // Its exit code also says "no" if only one of the two files has an owner.
    if (run({"dpkg-query", "-S", file, launcher}, output) < 0) {
        result.reason = "Can't check if it can be uninstalled";
        return result;
    }
    const std::string package = owner_of(output, file);
    if (package.empty()) {
        result.reason = "Added by hand, so it can only be hidden";
        return result;
    }
    if (package == "applaunch" || package == owner_of(output, launcher)) {
        result.reason = "Part of the launcher, can only be hidden";
        return result;
    }
    // A trial run, which removes nothing, fails if something else needs it.
    output.clear();
    if (run({"sudo", "-n", "dpkg", "--no-act", "--remove", package}, output) != 0) {
        result.reason = output.find("dependency problems") != std::string::npos
            ? "Another app needs it, so only hide it" : "It can't be uninstalled right now";
        return result;
    }
    output.clear();
    if (run({"dpkg-query", "-L", package}, output) != 0) {
        result.reason = "Can't check if it can be uninstalled";
        return result;
    }
    const std::string folder = file.substr(0, file.rfind('/') + 1);
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line))
        if (line != file && line.rfind(folder, 0) == 0 && line.size() > 8 &&
            line.compare(line.size() - 8, 8, ".desktop") == 0)
            result.also.push_back(line);
    result.package = package;
    return result;
}

// Returns what went wrong, or nothing. Runs outside the launcher's own service
// so that a restart of the launcher cannot stop it halfway.
inline std::string uninstall(const std::string &package, const Run &run)
{
    if (!valid_package(package)) return "Unknown app";
    std::string output;
    const int code = run({"sudo", "-n", "systemd-run", "--quiet", "--wait", "--collect",
                          "--setenv=DEBIAN_FRONTEND=noninteractive",
                          "dpkg", "--remove", package}, output);
    if (code == 0) return {};
    return code == 2 ? "Busy with another install. Try again later" : "Could not uninstall it";
}

} // namespace app_removal
