// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "contract.hpp"
#include "third_party/ayaori/soundfont.hpp"

namespace ivory {
using Font = ayaori::devices::SoundFont;
class Engine {
    static constexpr int maxLayers = 8;
    struct Lookup {
        uint8_t count{};
        std::array<uint16_t, maxLayers> zone{};
    };
    struct Voice {
        const Font::Region* zone{};
        uint32_t lane{}, id{};
        uint64_t serial{}, age{};
        double phase{}, ratio{}, left{}, right{}, pitch{}, step{}, endPitch{};
        uint32_t glide{}, delay{}, rise{}, hold{}, decay{}, tail{}, released{};
        double sustain{}, amplitude{}, tailMultiplier{};
        bool keyUp{};
        void lift() noexcept;
        bool tick(const Font&, double tuning, double&, double&) noexcept;
    };
    struct Filter {
        double i1{}, i2{};
        double sample(double input, double a, double g) noexcept;
    };
    uint32_t rate;
    Values values{};
    Font::Ptr font;
    const Font::Preset* patch{};
    std::array<Lookup, 128 * 128> lookup{};
    std::array<Voice, 64> voices{};
    uint64_t order{};
    unsigned voiceLimit{};
    Digest expected{};
    Filter left{}, right{};
    double gainLeft{}, gainRight{}, tuning{}, filterA{}, filterG{}, filterK{};
    Meters readout{};
    void reindex() noexcept;
    void recalculate() noexcept;
    void key(const AyEvent&) noexcept;
    void event(const AyEvent&) noexcept;

  public:
    explicit Engine(uint32_t sampleRate);
    void reset() noexcept;
    void process(const AyBlockV2&) noexcept;
    bool set(uint32_t index, float value) noexcept;
    float get(uint32_t index) const noexcept { return values[index]; }
    uint32_t save(uint8_t* bytes, uint32_t capacity) const noexcept;
    bool load(const uint8_t* bytes, uint32_t length) noexcept;
    bool bind(const AyMediaV2* media);
    Meters meters() const noexcept { return readout; }
};
} // namespace ivory
