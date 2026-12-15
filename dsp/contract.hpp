// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <aystate_v2.h>
#include <array>
#include <cstdint>

namespace ivory {
inline constexpr char moduleID[] = "org.ayaori.ivory-cart";
inline constexpr uint32_t firstID = 9401;
enum Control : uint32_t {
    volume,
    balance,
    cutoff,
    resonance,
    transpose,
    attack,
    release,
    polyphony,
    preset,
    count
};
inline constexpr AyParam parameters[count] = {
    {firstID + volume, 0, AY_AUTOMATE, -60, 6, -8, "Volume", "Console", nullptr},
    {firstID + balance, 0, AY_AUTOMATE, -100, 100, 0, "Pan", "Console", nullptr},
    {firstID + cutoff, 0, AY_AUTOMATE, 0, 100, 100, "Cutoff", "Console", nullptr},
    {firstID + resonance, 0, AY_AUTOMATE, 0, 100, 0, "Resonance", "Console", nullptr},
    {firstID + transpose, 0, AY_AUTOMATE, -12, 12, 0, "Tune", "Expansion Pak", nullptr},
    {firstID + attack, 0, AY_AUTOMATE, 0, 500, 0, "Attack", "Expansion Pak", nullptr},
    {firstID + release, 0, AY_AUTOMATE, 10, 400, 100, "Release", "Expansion Pak", nullptr},
    {firstID + polyphony, 0, AY_DISCRETE, 0, 3, 3, "Voices", "Expansion Pak", "8|16|32|64"},
    {firstID + preset, 0, AY_DISCRETE, 0, 2097151, 0, "Bank and program", "Cartridge", nullptr}};
using Values = std::array<float, count>;
using Digest = std::array<uint8_t, 32>;
constexpr uint32_t tag = 0x32435649; // "IVC2", little endian
constexpr uint32_t stateBytes = 12 + count * 8 + 32;
struct Meters {
    uint32_t voices;
    float left, right;
};
} // namespace ivory
