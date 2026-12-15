// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "dsp/contract.hpp"
#include "sdk/ayeditor.h"
#include "third_party/ayaori/factory_bank.hpp"
#include "third_party/ayaori/digest.hpp"
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define VERIFY(x)                                                                                            \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            throw std::runtime_error(std::string(__FILE__) + ":" + std::to_string(__LINE__) + " " #x);       \
    } while (false)

struct Module {
#ifdef _WIN32
    HMODULE handle;
    explicit Module(const std::filesystem::path& path) : handle(LoadLibraryW(path.c_str())) {
        VERIFY(handle);
    }
    ~Module() { FreeLibrary(handle); }
    template <class T> T get(const char* key) {
        auto fn = GetProcAddress(handle, key);
        VERIFY(fn);
        return reinterpret_cast<T>(fn);
    }
#else
    void* handle;
    explicit Module(const std::filesystem::path& path) : handle(dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL)) {
        if (!handle)
            throw std::runtime_error(dlerror());
    }
    ~Module() { dlclose(handle); }
    template <class T> T get(const char* key) {
        auto fn = dlsym(handle, key);
        VERIFY(fn);
        return reinterpret_cast<T>(fn);
    }
#endif
    Module(const Module&) = delete;
};
using Font = ayaori::devices::SoundFont;
inline AyMediaV2 media(std::span<const uint8_t> bytes) {
    auto sha = ayaori::devices::sha256(bytes);
    AyMediaV2 result{sizeof(AyMediaV2), 0, bytes.size(), bytes.data(), {}};
    for (size_t i = 0; i < 32; ++i)
        result.sha256[i] = uint8_t(std::stoul(sha.substr(2 * i, 2), nullptr, 16));
    return result;
}
struct Instrument {
    const AyPluginV2& api;
    void* handle;
    Instrument(const AyPluginV2& descriptor, uint32_t rate) : api(descriptor), handle(api.create(rate)) {
        VERIFY(handle);
    }
    Instrument(const Instrument&) = delete;
    ~Instrument() { api.destroy(handle); }
    float value(uint32_t index) {
        float v{};
        VERIFY(api.get(handle, ivory::firstID + index, &v) == AY_OK);
        return v;
    }
    void set(uint32_t index, float v) { VERIFY(api.set(handle, ivory::firstID + index, v) == AY_OK); }
    auto save() const {
        std::array<uint8_t, ivory::stateBytes> out{};
        VERIFY(api.save(handle, nullptr, 0) == out.size());
        VERIFY(api.save(handle, out.data(), uint32_t(out.size())) == out.size());
        return out;
    }
};
