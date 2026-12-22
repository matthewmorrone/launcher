#include "model/new_apps.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed: %s (line %d)\n", #x, __LINE__); std::exit(1); } } while (0)

int main()
{
    const auto dir = std::filesystem::temp_directory_path() / ("new-apps-" + std::to_string(::getpid()));
    std::filesystem::create_directories(dir);
    const std::string path = dir / "known-apps.txt";
    {
        NewApps apps(path);
        CHECK(!apps.is_new("Snake"));
        // Nothing shines the first time: these apps were already there.
        apps.update({"Settings", "Snake"}, 0);
        CHECK(!apps.is_new("Settings") && !apps.is_new("Snake"));

        apps.update({"Settings", "Snake", "AI & Voice"}, 10);
        CHECK(apps.is_new("AI & Voice") && !apps.is_new("Snake"));
        CHECK(!apps.opened("Snake") && !apps.opened("Missing"));
    }
    {
        // Still new after a restart, also for an app installed meanwhile.
        NewApps apps(path);
        apps.update({"Settings", "Snake", "AI & Voice", "Tank"}, 0);
        CHECK(apps.is_new("AI & Voice") && apps.is_new("Tank"));
        CHECK(apps.opened("AI & Voice") && !apps.is_new("AI & Voice"));
        CHECK(!apps.opened("AI & Voice"));
    }
    {
        NewApps apps(path);
        apps.update({"Settings", "Snake", "AI & Voice", "Tank"}, 0);
        CHECK(!apps.is_new("AI & Voice") && apps.is_new("Tank"));

        // Replacing an app's file does not make it new.
        apps.update({"Settings", "AI & Voice", "Tank"}, 100);
        CHECK(!apps.is_new("Snake"));
        apps.update({"Settings", "Snake", "AI & Voice", "Tank"}, 103);
        CHECK(!apps.is_new("Snake"));

        // Removing it and installing it again later does.
        apps.update({"Settings", "AI & Voice", "Tank"}, 200);
        apps.update({"Settings", "AI & Voice", "Tank"}, 250);
        apps.update({"Settings", "Snake", "AI & Voice", "Tank"}, 300);
        CHECK(apps.is_new("Snake"));
        CHECK(apps.opened("Snake"));
    }
    std::filesystem::remove_all(dir);
    return 0;
}
