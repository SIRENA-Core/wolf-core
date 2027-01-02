#include "world.hpp"
#include <algorithm>
#include <cmath>

namespace wolf {
float Effects::Animation::progress(uint64_t now) const {
    if (!length || now >= start + length) return 1;
    if (now <= start) return 0;
    return float(now - start) / float(length);
}

float Effects::scale() const {
    return std::lerp(from, to, zoom.progress(now));
}

std::array<int,3> Effects::screen_tone() const {
    auto result = tone_from;
    const float t = tone_change.progress(now);
    for (int i = 0; i < 3; ++i)
        result[i] += int((tone_to[i]-tone_from[i])*t);
    return result;
}

std::array<int,4> Effects::screen_flash() const {
    const auto remaining = screen_pulse.length - std::min(screen_pulse.length,now-screen_pulse.start);
    const int alpha = remaining ? int(255*remaining/screen_pulse.length) : 0;
    return {pulse_color[0],pulse_color[1],pulse_color[2],alpha};
}

float Effects::flash_strength(int64_t actor) const {
    if (actor != flashing || !flash.length || now < flash.start) return 0;
    if (!flash_repeating) return 1 - flash.progress(now);
    return 1 - float((now - flash.start) % flash.length) / float(flash.length);
}

bool Effects::animated() const {
    return tone_change.progress(now) < 1 || zoom.progress(now) < 1 || shake.progress(now) < 1 ||
           (flash_repeating && flash.length) || flash.progress(now) < 1 || vibration.progress(now) < 1 || screen_pulse.progress(now) < 1;
}

Point Effects::offset() const {
    if (now < shake.start || shake.progress(now) >= 1) return {};
    // Approximate the waveform with a triangle. Speed level five keeps
    // the previous eight-frame period. Native amplitudes still need comparison.
    const int phase = int(((now - shake.start) / 1000 * shake_speed) % 40);
    const int shift = int(std::lround((std::abs(phase - 20) - 10) * shake_power / 10.0));
    return shake_horizontal ? Point{shift,0} : Point{0,shift};
}

std::array<uint8_t,3> Effects::flash_base_color(float strength) const {
    std::array<uint8_t,3> base{};
    strength = std::clamp(strength, 0.f, 1.f);
    for (size_t i = 0; i < base.size(); ++i) {
        const float gain = 1.f + std::min(0, tint[i]) * strength / 100.f;
        base[i] = uint8_t(std::lround(255.f * std::clamp(gain, 0.f, 1.f)));
    }
    return base;
}

Point Effects::offset(int64_t actor) const {
    if (actor != vibrating || vibration.progress(now) >= 1) return {};
    const int sign = (now - vibration.start) / (1000 * interval) % 2 ? -1 : 1;
    return {sign * displacement.x, sign * displacement.y};
}

bool World::effect(const Command& cmd) {
    const auto& a = cmd.args;
    if (cmd.opcode == 151) {
        if ((a.size() != 2 && a.size() != 5) || (uint32_t(a[0]) >> 24) > 1) return false;
        const int duration = value(a[1]);
        if (duration < 0 || duration > 360000) return false;
        std::array<int,3> target = a.size() == 5
            ? std::array<int,3>{std::clamp(value(a[2]), 0, 200),
                                std::clamp(value(a[3]), 0, 200),
                                std::clamp(value(a[4]), 0, 200)}
            : std::array<int,3>{a[0]&255, (a[0]>>8)&255, (a[0]>>16)&255};
        const int peak = *std::max_element(target.begin(),target.end());
        if (peak > 200) return false;
        if (a[0] & 0x1000000) {
            // Approximate bright flashes with a bounded overlay. Normalize
            // the channels together so a green pulse doesn't clip to white.
            const int range = std::max(100,peak);
            for (size_t i = 0; i < target.size(); ++i)
                effects.pulse_color[i] = (target[i]*255+range-1)/range;
            effects.screen_pulse = {clock, uint64_t(duration+1)*1000};
            return true;
        }
        effects.tone_from = effects.screen_tone();
        effects.tone_to = target;
        effects.tone_change = {clock, uint64_t(duration)*1000};
        return true;
    }
    if (cmd.opcode == 280) {
        if (a.size() != 2) return false;
        const auto kind = uint32_t(a[0]) >> 8;
        const int power = a[0] & 15, speed = (a[0] >> 4) & 15;
        if (kind > 2 || power > 6 || speed > 6) return false;
        if (kind == 2) {
            effects.shake = {};
            return true;
        }
        const int frames_left = value(a[1]);
        if (frames_left < 0) return false;
        effects.shake_horizontal = kind == 1;
        effects.shake_power = power + 1;
        effects.shake_speed = speed + 1;
        effects.shake = {clock, uint64_t(frames_left) * 1000};
        return true;
    }
    if ((a.size() >= 3 && a.size() <= 8) && (a[0] & 15) == 0) {
        const int kind = (a[0] >> 4) & 15;
        const int duration = value(a[1]);
        const int first = value(a[2]);
        int last = a.size() >= 4 ? value(a[3]) : first;
        // Single-picture op=290 commands often leave the range-end argument at 0.
        if (last == 0 && first > 0) last = first;
        if (duration < 0 || duration > 360000) return false;
        const int p0 = a.size() > 4 ? value(a[4]) : 0;
        const int p1 = a.size() > 5 ? value(a[5]) : 0;
        const int p2 = a.size() > 6 ? value(a[6]) : 0;
        flush_pictures();
        const int now_frame = title_frame();
        if (kind == 0) { // Picture Flush (signed RGB flash delta -255..255 decaying back to tone)
            if (p0 < -255 || p0 > 255 || p1 < -255 || p1 > 255 || p2 < -255 || p2 > 255) return false;
            for (auto& layer : startup_pictures) {
                if (first <= layer.id && layer.id <= last && duration > 0)
                    layer.tint = TitlePicture::Tint{now_frame, duration, {
                        std::clamp(layer.tone[0] + p0, 0, 200),
                        std::clamp(layer.tone[1] + p1, 0, 200),
                        std::clamp(layer.tone[2] + p2, 0, 200)}, layer.tone};
            }
            return true;
        }
        if (kind == 1) { // ColorCorrect
            // Script operands may exceed the display range during a fade.
            // Saturate each channel before interpolation, including variable operands.
            const std::array<int,3> tone{std::clamp(p0, 0, 200), std::clamp(p1, 0, 200), std::clamp(p2, 0, 200)};
            for (auto& layer : startup_pictures) {
                if (first <= layer.id && layer.id <= last) {
                    if (duration > 0) layer.tint = TitlePicture::Tint{now_frame, duration, layer.tone, tone};
                    else { layer.tint.reset(); layer.tone = tone; }
                }
            }
            return true;
        }
        if (kind == 2) { // DrawPositionShift (offset_x, offset_y)
            for (auto& layer : startup_pictures) {
                if (first <= layer.id && layer.id <= last) {
                    if (duration > 0)
                        layer.shift = TitlePicture::Shift{now_frame, duration, layer.offset_x, layer.offset_y, p0, p1};
                    else {
                        layer.shift.reset();
                        layer.offset_x = p0;
                        layer.offset_y = p1;
                    }
                }
            }
            return true;
        }
        if (kind == 5) { // AutoFlush / blinking cursor highlight
            if (p0 < -255 || p0 > 255 || p1 < -255 || p1 > 255 || p2 < -255 || p2 > 255) return false;
            for (auto& layer : startup_pictures) {
                if (first <= layer.id && layer.id <= last) {
                    if (duration > 0 && (p0 != 0 || p1 != 0 || p2 != 0)) {
                        const auto base = layer.blink ? layer.blink->base : layer.tone;
                        layer.blink = TitlePicture::Blink{now_frame, duration, base, {p0, p1, p2}};
                    } else if (layer.blink) {
                        layer.tone = layer.blink->base;
                        layer.blink.reset();
                    }
                }
            }
            return true;
        }
        if (kind >= 3 && kind <= 15) {
            // Shake, Zoom, Flicker, AutoFlush, AutoEnlarge, AutoPatternSwitch,
            // AutoRotate, and WOLF 3.x picture effects.
            return true;
        }
        return false;
    }
    if (a.size() != 7 || a[3] != 0) return false;
    int duration = value(a[1]);
    if (duration < 0) return false;
    int x = value(a[4]), y = value(a[5]), z = value(a[6]);
    if (a[0] == 2 && !a[2]) {
        // Map zoom is a percentage. Both renderers project the original
        // viewport, so enlarging it does not allocate a scaled map buffer.
        if (z < 1 || z > 999999 || x < 0 || x > config.width || y < 0 || y > config.height) return false;
        effects.from = effects.scale();
        effects.to = float(z) / 100;
        effects.center = {x, y};
        effects.zoom = {clock, uint64_t(duration) * 1000};
        return true;
    }
    const int id = value(a[2]);
    const auto slot = follower_slot(id);
    if (id < Effects::player && !slot) return false;
    const int64_t target = id == -1 ? int64_t(event_id) : id;
    const bool missing_actor = slot
        ? (*slot >= followers.size() || followers[*slot].empty())
        : id >= 0 && std::none_of(place.map.events.begin(), place.map.events.end(),
            [target](const Event& event) { return event.id == target; });
    if (a[0] == 1 || a[0] == 33 || a[0] == 49) {
        // Additive character flash (0x01) and auto-flash/blink (0x21) gains can
        // exceed one full copy of the source sprite. Keep the gain until blending.
        // The documented character flash range includes -100 (black).
        // Retain legacy positive gains up to 300, used by existing games.
        if (x < -100 || x > 300 || y < -100 || y > 300 || z < -100 || z > 300) return false;
        if (missing_actor) return true;
        // 0x31 character automatic flash repeats a decaying color flash
        // until either the interval or all RGB amounts are reset.
        if (a[0] == 49 && (!duration || !(x || y || z))) {
            if (effects.flashing == target && effects.flash_repeating) {
                effects.flash = {};
                effects.flash_repeating = false;
            }
            return true;
        }
        effects.flash_repeating = a[0] == 49;
        effects.tint = {x, y, z};
        effects.flashing = target;
        effects.flash = {clock, uint64_t(duration) * 1000};
        return true;
    }
    if (a[0] == 17) {
        if (duration > 600 || x < -64 || x > 64 || y < -64 || y > 64 ||
            z < 0 || z > 10000) return false;
        if (missing_actor) return true;
        // Zero repetitions stop the target's vibration. The interval may be
        // zero on a stop and must never become the divisor in Effects::offset.
        if (!z) {
            if (effects.vibrating == target) effects.vibration = {};
            return true;
        }
        // A positive repeat count needs a representable interval. A zero
        // authoring interval uses the fastest visual tick, just as the
        // picture blink period has a one-frame lower bound.
        duration = std::max(1, duration);
        effects.vibrating = target;
        effects.displacement = {x, y};
        effects.interval = duration;
        effects.vibration = {clock, uint64_t(duration) * z * 1000};
        return true;
    }
    return false;
}
} // namespace wolf
