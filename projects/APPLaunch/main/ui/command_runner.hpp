#pragma once

#include <string>
#include <vector>

// Runs a command without a shell, waits for it and collects what it prints.
// Returns its exit code, or -1 if it could not run or was killed.
int run_command_and_wait(const std::vector<std::string> &command, std::string &output);
