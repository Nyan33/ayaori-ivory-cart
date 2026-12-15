// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp/engine.hpp"
#include "sdk/ayeditor.h"
#include <cstring>
#include <new>
namespace {
using namespace ivory;
void* create(uint32_t rate) {
    return rate >= 8000 && rate <= 192000 ? new (std::nothrow) Engine(rate) : nullptr;
}
void destroy(void* ptr) {
    delete static_cast<Engine*>(ptr);
}
void reset(void* ptr) {
    if (ptr)
        static_cast<Engine*>(ptr)->reset();
}
int32_t process(void*, const AyBlockV2*);
int32_t get(const void* ptr, uint32_t id, float* value) {
    const auto i = id - firstID;
    if (!ptr || !value || i >= count)
        return AY_INVALID;
    *value = static_cast<const Engine*>(ptr)->get(i);
    return AY_OK;
}
int32_t set(void* ptr, uint32_t id, float value) {
    return ptr && static_cast<Engine*>(ptr)->set(id - firstID, value) ? AY_OK : AY_INVALID;
}
uint32_t save(const void* ptr, uint8_t* data, uint32_t cap) {
    return ptr ? static_cast<const Engine*>(ptr)->save(data, cap) : 0;
}
int32_t load(void* ptr, const uint8_t* data, uint32_t length) {
    return ptr && static_cast<Engine*>(ptr)->load(data, length) ? AY_OK : AY_INVALID;
}
int32_t bind(void* ptr, const AyMediaV2* media) {
    try {
        return ptr && static_cast<Engine*>(ptr)->bind(media) ? AY_OK : AY_INVALID;
    } catch (...) {
        return AY_INVALID;
    }
}
constexpr AyPluginV2 api{AY_ABI_V2,
                         sizeof(AyPluginV2),
                         AY_INSTRUMENT_V2,
                         AY_MIDI_V2 | AY_GLIDE_V2 | AY_MEDIA_V2,
                         0,
                         2,
                         count,
                         0,
                         moduleID,
                         "Ivory Cart",
                         "Ayaori",
                         IVORY_VERSION,
                         parameters,
                         create,
                         destroy,
                         reset,
                         process,
                         get,
                         set,
                         save,
                         load,
                         bind};
int32_t process(void* ptr, const AyBlockV2* b) {
    if (!ptr || !ay_validate_block_v2(&api, b))
        return ay_silence_v2(b, AY_INVALID);
    static_cast<Engine*>(ptr)->process(*b);
    return AY_OK;
}
uint32_t capture(const void* instance, uint8_t* dst, uint32_t cap) {
    if (!instance || !dst || cap < sizeof(Meters))
        return 0;
    const auto meters = static_cast<const Engine*>(instance)->meters();
    std::memcpy(dst, &meters, sizeof(Meters));
    return sizeof(Meters);
}
constexpr AyTelemetryV1 telemetry{AY_EDITOR_ABI_V1, sizeof(AyTelemetryV1), sizeof(Meters), 0, moduleID,
                                  capture};
} // namespace
extern "C" AY_V2_EXPORT const AyPluginV2* ayaori_plugin_v2(uint32_t abi) {
    return abi == AY_ABI_V2 ? &api : nullptr;
}
extern "C" AY_V2_EXPORT const AyTelemetryV1* ayaori_telemetry_v1(uint32_t abi) {
    return abi == AY_EDITOR_ABI_V1 ? &telemetry : nullptr;
}
