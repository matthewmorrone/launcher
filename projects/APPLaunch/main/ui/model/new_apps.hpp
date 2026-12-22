#pragma once

#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

// Remembers which apps are newly installed: everything that appears after the
// first run counts as new until it is opened. The names that are not new are
// kept in a small text file, so an app installed while the launcher was off
// is noticed too.
class NewApps
{
public:
    // An app file being replaced can vanish for a moment. Only an app that was
    // gone for longer than this counts as installed again.
    static constexpr long long kGoneSeconds = 60;

    explicit NewApps(std::string path) : path_(std::move(path)) {}

    // Tells it which apps exist now. `now` is a clock in seconds.
    void update(const std::vector<std::string> &installed, long long now)
    {
        if (!loaded_) load();
        const std::set<std::string> present(installed.begin(), installed.end());
        bool changed = false;
        if (first_run_) {
            known_ = present;
            first_run_ = false;
            changed = true;
        }
        for (const auto &name : known_)
            if (!present.count(name)) gone_since_.emplace(name, now);
        for (auto gone = gone_since_.begin(); gone != gone_since_.end();) {
            if (!present.count(gone->first)) {
                ++gone;
                continue;
            }
            if (now - gone->second > kGoneSeconds) changed |= known_.erase(gone->first) > 0;
            gone = gone_since_.erase(gone);
        }
        installed_ = present;
        if (changed) save();
    }

    bool is_new(const std::string &name) const
    {
        return installed_.count(name) && !known_.count(name);
    }

    // Returns true if the app was new until now.
    bool opened(const std::string &name)
    {
        if (!is_new(name)) return false;
        known_.insert(name);
        save();
        return true;
    }

private:
    void load()
    {
        loaded_ = true;
        std::ifstream in(path_);
        first_run_ = !in;
        std::string line;
        while (std::getline(in, line))
            if (!line.empty()) known_.insert(line);
    }

    void save() const
    {
        const std::string tmp = path_ + ".tmp";
        {
            std::ofstream out(tmp, std::ios::trunc);
            for (const auto &name : known_) out << name << '\n';
            out.flush();
            if (!out) return;
        }
        std::rename(tmp.c_str(), path_.c_str());
    }

    std::string path_;
    std::set<std::string> known_;
    std::set<std::string> installed_;
    std::map<std::string, long long> gone_since_;
    bool loaded_ = false;
    bool first_run_ = false;
};
