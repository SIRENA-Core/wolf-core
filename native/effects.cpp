#include "world.hpp"
#include <algorithm>

namespace wolf {
float Effects::Animation::progress(uint64_t now) const {
    if (!length || now >= start + length) return 1;
    if (now <= start) return 0;
    return float(now - start) / float(length);
}

float Effects::scale() const {
    return from + (to - from) * zoom.progress(now);
}

bool Effects::animated() const {
    return zoom.progress(now) < 1 || shake.progress(now) < 1 ||
           flash.progress(now) < 1 || vibration.progress(now) < 1;
}

Point Effects::offset() const {
    // Small horizontal screen shake. The original waveform is not known.
    if (shake.progress(now) >= 1) return {};
    constexpr int shift[] = {4, 2, 0, -2, -4, -2, 0, 2};
    return {shift[(now - shake.start) / 1000 % 8], 0};
}

Point Effects::offset(uint32_t event) const {
    if (event != vibrating || vibration.progress(now) >= 1) return {};
    const int sign = (now - vibration.start) / (1000 * interval) % 2 ? -1 : 1;
    return {sign * displacement.x, sign * displacement.y};
}

bool World::effect(const Command& cmd) {
    const auto& a = cmd.args;
    if (cmd.opcode == 280) {
        if (a.size() != 2 || a[0] != 68) return false;
        int frames_left = value(a[1]);
        if (frames_left < 0) return false;
        effects.shake = {clock, uint64_t(frames_left) * 1000};
        return true;
    }
    if (a.size() != 7 || a[3] != 0) return false;
    int duration = value(a[1]);
    if (duration < 0) return false;
    int x = value(a[4]), y = value(a[5]), z = value(a[6]);
    if (a[0] == 2 && !a[2]) {
        if (z < 100 || z > 400 || x < 0 || x > 320 || y < 0 || y > 240) return false;
        effects.from = effects.scale();
        effects.to = float(z) / 100;
        effects.center = {x, y};
        effects.zoom = {clock, uint64_t(duration) * 1000};
        return true;
    }
    if (a[2] != -1) return false; // current map event
    if (a[0] == 1) {
        if (x < 0 || x > 100 || y < 0 || y > 100 || z < 0 || z > 100) return false;
        effects.tint = {x, y, z};
        effects.flashing = event_id;
        effects.flash = {clock, uint64_t(duration) * 1000};
        return true;
    }
    if (a[0] == 17) {
        if (!duration || duration > 600 || x < -64 || x > 64 || y < -64 || y > 64 ||
            z < 0 || z > 10000) return false;
        effects.vibrating = event_id;
        effects.displacement = {x, y};
        effects.interval = duration;
        effects.vibration = {clock, uint64_t(duration) * z * 1000};
        return true;
    }
    return false;
}
} // namespace wolf
