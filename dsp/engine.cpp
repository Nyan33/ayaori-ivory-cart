// SPDX-License-Identifier: AGPL-3.0-only
#include "engine.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ivory {
namespace {
constexpr double pi = std::numbers::pi_v<double>;
uint32_t frames(int tc, int keyScale, uint32_t rate) noexcept {
    return tc == -32768
               ? 0u
               : uint32_t(std::lround(rate * std::exp2(std::clamp(tc + keyScale, -12000, 8000) / 1200.0)));
}
Digest digest(const Font& f) {
    auto hex = [](int c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    Digest d{};
    for (size_t i = 0; i < d.size(); ++i)
        d[i] = uint8_t(16 * hex(f.digest()[i * 2]) + hex(f.digest()[i * 2 + 1]));
    return d;
}
} // namespace

Engine::Engine(uint32_t sampleRate) : rate(sampleRate) {
    for (uint32_t i = 0; i < count; ++i)
        values[i] = parameters[i].initial;
    recalculate();
}
void Engine::reset() noexcept {
    voices.fill({});
    order = 0;
    left = {};
    right = {};
    readout = {};
}
void Engine::reindex() noexcept {
    const auto number = int(values[preset]);
    patch = font ? font->find(number / 128, number % 128) : nullptr;
    if (!patch)
        return;
    for (auto& row : lookup)
        row.count = 0;
    // Build this table only off the processing thread. Cap layering explicitly,
    // preserving SF2 zone order. It costs a fixed 8 indices per key/velocity.
    for (size_t i = 0; i < patch->zones.size(); ++i) {
        const auto& z = patch->zones[i];
        for (int k = z.keyLo; k <= z.keyHi; ++k)
            for (int v = z.velLo; v <= z.velHi; ++v) {
                auto& row = lookup[size_t(k * 128 + v)];
                if (row.count < maxLayers)
                    row.zone[row.count++] = uint16_t(i);
            }
    }
}
bool Engine::bind(const AyMediaV2* m) {
    if (!m) {
        reset();
        font.reset();
        patch = nullptr;
        return true; // Keep saved media identity for relink.
    }
    if (m->size != sizeof(*m) || m->reserved || !m->data || m->bytes < 12 || m->bytes > Font::MaxFileBytes)
        return false;
    auto next = Font::parse({m->data, m->data + m->bytes});
    const auto actual = digest(*next);
    if (!std::equal(actual.begin(), actual.end(), m->sha256))
        return false;
    if (expected != Digest{} && actual != expected)
        return false;
    const int number = int(values[preset]);
    if (!next->find(number / 128, number % 128)) {
        if (expected != Digest{})
            return false;
        const auto& p = next->presets().front();
        values[preset] = float(128 * p.bank + p.program);
    }
    reset();
    expected = actual;
    font = std::move(next);
    reindex();
    return true;
}
uint32_t Engine::save(uint8_t* bytes, uint32_t cap) const noexcept {
    if (!bytes)
        return cap ? 0 : stateBytes;
    if (cap < stateBytes ||
        ay_save_params_v2(tag, parameters, count, values.data(), bytes, cap) != stateBytes - 32)
        return 0;
    std::copy(expected.begin(), expected.end(), bytes + stateBytes - 32);
    return stateBytes;
}
bool Engine::load(const uint8_t* bytes, uint32_t length) noexcept {
    Values next{};
    if (!bytes || length != stateBytes ||
        ay_load_params_v2(tag, parameters, count, next.data(), bytes, length - 32) != AY_OK)
        return false;
    Digest pin{};
    std::copy_n(bytes + length - 32, 32, pin.begin());
    const int program = int(next[preset]);
    if (font && (expected != pin || !font->find(program / 128, program % 128)))
        return false;
    reset();
    values = next;
    expected = pin;
    reindex();
    recalculate();
    return true;
}
void Engine::recalculate() noexcept {
    voiceLimit = 8u << unsigned(values[polyphony]);
    const double level = values[volume] <= -60 ? 0 : std::pow(10., values[volume] / 20.);
    gainLeft = level * std::cos(std::max(0.f, values[balance]) * pi / 200.);
    gainRight = level * std::cos(std::min(0.f, values[balance]) * pi / 200.);
    tuning = std::exp2(values[transpose] / 12.);
    const double hz = std::min(20000., rate * .44) * std::exp2(.1 * (values[cutoff] - 100.));
    filterG = std::tan(pi * hz / rate);
    filterK = std::sqrt(2.) * std::exp2(-.04 * values[resonance]);
    filterA = 1. / (1. + filterG * (filterG + filterK));
}
bool Engine::set(uint32_t idx, float value) noexcept {
    if (idx >= count || !ay_value_v2(parameters + idx, value))
        return false;
    if (idx == preset && font && !font->find(int(value) / 128, int(value) % 128))
        return false;
    if (value == values[idx])
        return true;
    values[idx] = value;
    if (idx == preset) {
        reset();
        reindex();
    } else if (idx == polyphony) {
        recalculate();
        for (size_t i = voiceLimit; i < voices.size(); ++i)
            voices[i] = {};
    } else
        recalculate();
    return true;
}
void Engine::Voice::lift() noexcept {
    if (keyUp)
        return;
    keyUp = true;
    if (!tail || age <= delay)
        zone = nullptr;
}
bool Engine::Voice::tick(const Font& f, double tuning, double& l, double& r) noexcept {
    const auto& z = *zone;
    auto elapsed = age++;
    if (glide) {
        pitch += step;
        if (!--glide)
            pitch = endPitch;
    }
    if (elapsed < delay)
        return true;
    elapsed -= delay;
    if (keyUp) {
        if (released++ >= tail)
            return false;
        amplitude *= tailMultiplier;
    } else if (elapsed < rise)
        amplitude = double(elapsed) / rise;
    else if (elapsed < rise + hold)
        amplitude = 1.;
    else
        amplitude = std::exp(sustain * (decay ? std::min(1., double(elapsed - rise - hold) / decay) : 1.));
    const bool loop = z.loopMode == 1 || (z.loopMode == 3 && !keyUp);
    if (loop && phase >= z.loopEnd)
        phase = z.loopFirst + std::fmod(phase - z.loopFirst, z.loopEnd - z.loopFirst);
    if (phase >= z.end)
        return false;
    const int a = int(phase);
    const int b = loop && a + 1 == z.loopEnd ? z.loopFirst : std::min(a + 1, z.end - 1);
    const auto x = amplitude * std::lerp(double(f.sample(a)), double(f.sample(b)), phase - a);
    l += x * left;
    r += x * right;
    phase += ratio * tuning * std::exp2(pitch / 12.);
    return true;
}
void Engine::key(const AyEvent& e) noexcept {
    if (!patch)
        return;
    const int note = int(std::lround(e.value));
    const int vel = std::clamp(int(std::lround(e.velocity * 127.)), 1, 127);
    const auto& row = lookup[size_t(note * 128 + vel)];
    for (auto& v : voices)
        if (v.zone && v.id == e.id && v.lane == e.lane)
            v = {};
    for (uint8_t j = 0; j < row.count; ++j) {
        const auto& z = patch->zones[row.zone[j]];
        if (z.exclusive)
            for (auto& v : voices)
                if (v.zone && v.lane == e.lane && v.id != e.id && v.zone->exclusive == z.exclusive)
                    v = {};
        auto last = voices.begin() + voiceLimit;
        auto slot = std::find_if(voices.begin(), last, [](const Voice& v) { return !v.zone; });
        if (slot == last)
            slot = std::min_element(voices.begin(), last, [](const Voice& a, const Voice& b) {
                return a.keyUp != b.keyUp ? a.keyUp : a.serial < b.serial;
            });
        auto& v = *slot;
        v = {};
        v.zone = &z;
        v.serial = ++order;
        v.lane = e.lane;
        v.id = e.id;
        const int key = z.keyOverride == -1 ? note : z.keyOverride;
        const double level =
            (z.velOverride == -1 ? e.velocity : z.velOverride / 127.) * std::pow(10., -.005 * z.attenuation);
        const double pan = (z.pan + 500) * pi / 2000.;
        v.left = level * std::cos(pan);
        v.right = level * std::sin(pan);
        v.delay = frames(z.delay, 0, rate);
        v.rise = frames(z.attack, 0, rate) + uint32_t(std::lround(values[attack] * rate / 1000.));
        v.hold = frames(z.hold, z.keyHold * (60 - key), rate);
        v.decay = frames(z.decay, z.keyDecay * (60 - key), rate);
        v.tail = uint32_t(std::lround(frames(z.release, 0, rate) * (values[release] / 100.)));
        v.sustain = -z.sustain * std::log(10.) / 200.;
        v.tailMultiplier = v.tail ? std::exp(-11.513 / v.tail) : 0.;
        v.phase = z.first;
        v.pitch = e.value;
        v.ratio =
            (double(z.rate) / rate) * std::exp2(((key - z.root) * z.scale + z.tune) / 1200. - note / 12.);
    }
}
void Engine::event(const AyEvent& e) noexcept {
    switch (e.kind) {
    case AY_PARAMETER:
        set(e.id - firstID, e.value);
        break;
    case AY_ON:
        key(e);
        break;
    case AY_OFF:
    case AY_GLIDE:
        for (auto& v : voices)
            if (v.zone && v.lane == e.lane && v.id == e.id) {
                if (e.kind == AY_OFF)
                    v.lift();
                else {
                    v.step = (e.value - v.pitch) / e.duration;
                    v.glide = e.duration;
                    v.endPitch = e.value;
                }
            }
        break;
    case AY_PANIC:
        reset();
        break;
    }
}
// Topology-preserving state-variable low-pass. At neutral settings the
// output is dry, but the integrators keep tracking the signal.
double Engine::Filter::sample(double x, double a, double g) noexcept {
    const double b = a * (i1 + g * (x - i2));
    const double low = i2 + g * b;
    i1 = b * 2 - i1;
    i2 = low * 2 - i2;
    if (std::abs(i1) < 1e-28)
        i1 = 0.;
    if (std::abs(i2) < 1e-28)
        i2 = 0.;
    return low;
}
void Engine::process(const AyBlockV2& b) noexcept {
    readout = {};
    uint32_t cursor = 0;
    for (uint32_t i = 0; i < b.frames; ++i) {
        while (cursor < b.count && b.events[cursor].frame == i)
            event(b.events[cursor++]);
        double l = 0, r = 0;
        for (unsigned j = 0; j < voiceLimit; ++j) {
            auto& v = voices[j];
            if (v.zone && !v.tick(*font, tuning, l, r))
                v = {};
        }
        const auto fl = left.sample(l, filterA, filterG), fr = right.sample(r, filterA, filterG);
        if (values[cutoff] < 100 || values[resonance] > 0) {
            l = fl;
            r = fr;
        }
        const float xl = float(gainLeft * l), xr = float(gainRight * r);
        b.output[2 * i] = xl;
        b.output[2 * i + 1] = xr;
        readout.left = std::max(readout.left, std::abs(xl));
        readout.right = std::max(readout.right, std::abs(xr));
    }
    for (const auto& v : voices)
        readout.voices += v.zone != nullptr;
}
} // namespace ivory
