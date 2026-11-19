#pragma once
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

// Use gravity-vector changes as well as acceleration, so picking up or tilting
// the device wakes the display. Missing samples reset the baseline.
class MotionWakeDetector {
public:
    bool sample(const std::array<double, 3> &value) {
        double delta = 0;
        for (unsigned i = 0; i < 3; ++i) {
            const double difference = value[i] - previous_[i];
            delta += difference * difference;
        }
        const bool moved = valid_ && delta > 2.25; // 1.5 m/s^2 vector change
        previous_ = value;
        valid_ = true;
        return moved;
    }
    void reset() { valid_ = false; }
private:
    std::array<double, 3> previous_{};
    bool valid_ = false;
};

inline bool read_motion_acceleration(std::array<double, 3> &sample) {
    // Discover by name rather than depending on IIO enumeration order.
    static std::string device;
    auto read_number = [](const std::string &path, double &value) {
        FILE *file = std::fopen(path.c_str(), "r");
        if (!file) return false;
        const bool ok = std::fscanf(file, "%lf", &value) == 1 && std::isfinite(value);
        std::fclose(file);
        return ok;
    };
    if (device.empty()) {
        for (int i = 0; i < 16; ++i) {
            std::string candidate = "/sys/bus/iio/devices/iio:device" + std::to_string(i);
            FILE *file = std::fopen((candidate + "/name").c_str(), "r");
            if (!file) continue;
            char name[32]{};
            const bool matches = std::fscanf(file, "%31s", name) == 1 && std::string(name) == "bmi270";
            std::fclose(file);
            if (matches) { device = candidate; break; }
        }
    }
    if (device.empty()) return false;
    double scale;
    if (!read_number(device + "/in_accel_scale", scale)) return false;
    for (unsigned i = 0; i < 3; ++i) {
        std::string path = device + "/in_accel_" + "xyz"[i] + "_raw";
        if (!read_number(path, sample[i])) return false;
        sample[i] *= scale;
    }
    return true;
}
