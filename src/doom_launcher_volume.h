#ifndef DOOM_LAUNCHER_VOLUME_H
#define DOOM_LAUNCHER_VOLUME_H

#include <algorithm>
#include <atomic>
#include <string>

// Percentages are relative to the original launcher mix. A mute checkbox
// never overwrites the level, and the game has its own volume control.
class DoomLauncherVolume {
    std::atomic<int> level{100};
    float current = 1.0f; // Owned by the 48 kHz callback while the stream runs.

public:
    int percent() const { return level.load(std::memory_order_relaxed); }
    void set(int value) { level.store(std::clamp(value, 0, 100), std::memory_order_relaxed); }

    void load(const std::string& value) {
        if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos) return;
        int n = 0;
        for (char c : value) n = std::min(100, n * 10 + c - '0');
        set(n);
    }

    float target() const { return percent() * 0.01f; }
    void prime() { current = target(); } // Before opening the device.
    float advance(float goal) {
        // Slew over at most 10 ms to avoid a step in the waveform while dragging.
        constexpr float step = 1.0f / 480.0f;
        current = std::clamp(goal, current - step, current + step);
        return current;
    }
};

#endif
