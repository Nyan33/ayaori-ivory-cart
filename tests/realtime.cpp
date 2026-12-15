// SPDX-License-Identifier: AGPL-3.0-only
// Link the same renderer into this test executable so even Windows observes
// its calls to operator new. Bank parsing and indexing belong outside the block.
#include "module.hpp"
#include "dsp/engine.hpp"
#include <iostream>
#include <cstdlib>
#include <new>
#include <cmath>

namespace {
thread_local bool active = false;
thread_local unsigned changes = 0;
void* allocate(std::size_t n) {
    if (active)
        ++changes;
    if (auto p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}
void releaseMemory(void* p) noexcept {
    if (active && p)
        ++changes;
    std::free(p);
}
} // namespace
void* operator new(std::size_t n) {
    return allocate(n);
}
void* operator new[](std::size_t n) {
    return allocate(n);
}
void operator delete(void* p) noexcept {
    releaseMemory(p);
}
void operator delete[](void* p) noexcept {
    releaseMemory(p);
}
void operator delete(void* p, std::size_t) noexcept {
    releaseMemory(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    releaseMemory(p);
}

int main() try {
    active = true;
    auto* p = ::operator new(152);
    ::operator delete(p);
    active = false;
    VERIFY(changes == 2);
    changes = 0;

    using namespace ivory;
    const auto bytes = ayaori::devices::factoryBank();
    const auto sf = media(bytes);
    auto synth = std::make_unique<Engine>(48000);
    VERIFY(synth->bind(&sf));
    std::array<float, 512> audio{};
    std::array<AyEvent, 100> events{};
    AyBlockV2 block{sizeof(AyBlockV2),       256, 0, nullptr, audio.data(), events.data(),
                    uint32_t(events.size()), 0};
    for (uint32_t i = 0; i < 96; ++i)
        events[i] = {i, AY_ON, i % 16, i + 1, 0, float(34 + (i % 48)), .38f, 0};
    events[96] = {101, AY_GLIDE, 15, 96, 544, 60.f, 0, 0};
    events[97] = {205, AY_OFF, 14, 95, 0, 80.f, 0, 0};
    events[98] = {219, AY_PARAMETER, AY_GLOBAL, firstID + resonance, 0, 12.f, 0, 0};
    events[99] = {241, AY_PARAMETER, AY_GLOBAL, firstID + cutoff, 0, 88.f, 0, 0};
    double energy = 0;
    for (unsigned n = 0; n < 4; ++n) {
        VERIFY(synth->set(polyphony, float(n)));
        for (int i = 0; i < 64; ++i) {
            active = true;
            if (i % 8 == 0)
                synth->reset();
            synth->process(block);
            auto meters = synth->meters();
            active = false;
            VERIFY(meters.voices == (8u << n));
            for (auto f : audio) {
                VERIFY(std::isfinite(f));
                energy += f * f;
            }
            block.position += block.frames;
        }
    }
    VERIFY(energy > 1.0 && changes == 0);
    std::cout
        << "256 blocks; up to 64 voices; no C++ allocations or deletes during reset, render or telemetry\n";
    return 0;
} catch (std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
