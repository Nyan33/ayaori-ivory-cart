// SPDX-License-Identifier: AGPL-3.0-only
#include "module.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
#include <fstream>
using namespace ivory;

namespace {
using Stream = std::vector<float>;
Stream render(Instrument& s, int length, uint32_t quantum, std::vector<AyEvent> events) {
    Stream out(size_t(length) * 2, 123);
    size_t index = 0;
    for (uint32_t start = 0; start < uint32_t(length);) {
        const auto n = std::min(uint32_t(length) - start, quantum);
        const auto j = index;
        while (index < events.size() && events[index].frame < start + n)
            events[index++].frame -= start;
        AyBlockV2 b{
            sizeof(b),           n, start, nullptr, out.data() + 2 * start, j == index ? nullptr : &events[j],
            uint32_t(index - j), 0};
        VERIFY(s.api.process(s.handle, &b) == AY_OK);
        start += n;
    }
    for (float sample : out)
        VERIFY(std::isfinite(sample));
    return out;
}
constexpr AyEvent on{0, AY_ON, 0, 1, 0, 69, 1, 0};
float peak(const Stream& stream) {
    float p = 0;
    for (auto x : stream)
        p = std::max(p, std::abs(x));
    return p;
}
void identity(const AyPluginV2& api) {
    Instrument a(api, 48000), b(api, 48000);
    auto bytes = ayaori::devices::factoryBank();
    const auto bank = media(bytes);
    const auto detached = a.save();
    VERIFY(peak(render(a, 4096, 256, {on})) == 0);
    VERIFY(api.bind(a.handle, &bank) == AY_OK);
    a.set(preset, 135);
    a.set(volume, -6);
    a.set(balance, 22);
    VERIFY(api.set(a.handle, firstID + preset, 7) == AY_INVALID);
    auto patch = a.save();
    VERIFY(patch != detached);
    VERIFY(std::equal(patch.end() - 32, patch.end(), bank.sha256));
    VERIFY(api.load(b.handle, patch.data(), patch.size()) == AY_OK);
    VERIFY(peak(render(b, 4096, 256, {on})) == 0);
    auto mismatch = bytes;
    const char name[] = "Thread Studies";
    auto where = std::search(mismatch.begin(), mismatch.end(), name, name + sizeof(name) - 1);
    VERIFY(where != mismatch.end());
    *where = 'X';
    const auto wrong = media(mismatch);
    VERIFY(api.bind(b.handle, &wrong) == AY_INVALID);
    VERIFY(api.bind(b.handle, &bank) == AY_OK && b.save() == patch);
    VERIFY(peak(render(b, 8192, 127, {on})) > .01f);
    VERIFY(api.bind(b.handle, nullptr) == AY_OK && b.save() == patch);
    VERIFY(peak(render(b, 8192, 256, {on})) == 0);
    VERIFY(api.bind(a.handle, &wrong) == AY_INVALID && a.save() == patch);
    auto bad = bank;
    bad.sha256[0] ^= 1;
    VERIFY(api.bind(a.handle, &bad) == AY_INVALID);
    bad = bank;
    bad.reserved = 1;
    VERIFY(api.bind(a.handle, &bad) == AY_INVALID);
    bad = bank;
    bad.bytes -= 4;
    VERIFY(api.bind(a.handle, &bad) == AY_INVALID);
    bad = bank;
    bad.bytes = Font::MaxFileBytes + 1;
    VERIFY(api.bind(a.handle, &bad) == AY_INVALID);
    auto invalid = patch;
    invalid.back() ^= 1;
    VERIFY(api.load(a.handle, invalid.data(), invalid.size()) == AY_INVALID && a.save() == patch);
    invalid = patch;
    invalid[20] = invalid[12];
    VERIFY(api.load(a.handle, invalid.data(), invalid.size()) == AY_INVALID && a.save() == patch);
    VERIFY(api.load(a.handle, patch.data(), patch.size() - 1) == AY_INVALID);
    VERIFY(peak(render(a, 8192, 127, {on})) > .01f);
    VERIFY(api.set(a.handle, firstID + release, INFINITY) == AY_INVALID);
    VERIFY(api.set(a.handle, firstID + polyphony, 2.1f) == AY_INVALID);
    VERIFY(api.set(a.handle, firstID + preset, NAN) == AY_INVALID);
    VERIFY(a.save() == patch);
}
void timing(const AyPluginV2& api, unsigned rate) {
    auto bytes = ayaori::devices::factoryBank();
    auto bank = media(bytes);
    Instrument a(api, rate);
    VERIFY(api.bind(a.handle, &bank) == AY_OK);
    auto original = a.save();
    std::vector<AyEvent> events{{1, AY_ON, 0, 11, 0, 69, 1, 0},
                                {255, AY_ON, 2, 11, 0, 60, .75f, 0},
                                {256, AY_PARAMETER, AY_GLOBAL, firstID + balance, 0, -34, 0, 0},
                                {257, AY_GLIDE, 2, 11, 2000, 62, 0, 0},
                                {1234, AY_OFF, 0, 11, 0, 69, 0, 0},
                                {2000, AY_PARAMETER, AY_GLOBAL, firstID + cutoff, 0, 56, 0, 0},
                                {2600, AY_PARAMETER, AY_GLOBAL, firstID + resonance, 0, 14, 0, 0},
                                {3500, AY_OFF, 2, 11, 0, 60, 0, 0},
                                {8101, AY_PANIC, AY_GLOBAL, 0, 0, 0, 0, 0}};
    auto ref = render(a, 9000, 256, events);
    VERIFY(ref[0] == 0 && ref[1] == 0 && peak(ref) > .005f);
    VERIFY(std::all_of(ref.begin() + 16202, ref.end(), [](float x) { return x == 0; }));
    for (auto block : {1, 7, 128, 255}) {
        VERIFY(api.load(a.handle, original.data(), original.size()) == AY_OK);
        VERIFY(ref == render(a, 9000, block, events));
    }
    VERIFY(api.load(a.handle, original.data(), original.size()) == AY_OK);
    auto tone = render(a, int(rate), 256, {on});
    int crossings = 0;
    for (size_t i = 2; i < tone.size(); i += 2)
        crossings += tone[i] >= 0 && tone[i - 2] < 0;
    VERIFY(crossings >= 437 && crossings <= 441);
    api.reset(a.handle);
    a.set(volume, -60);
    VERIFY(peak(render(a, 4096, 256, {on})) == 0);
    api.reset(a.handle);
    a.set(volume, -6);
    a.set(balance, -100);
    auto left = render(a, 8192, 256, {on});
    VERIFY(peak(left) > .01);
    for (size_t i = 1; i < left.size(); i += 2)
        VERIFY(std::abs(left[i]) < 1e-10);
    auto invalid = on;
    invalid.frame = 256;
    float out[512];
    std::fill_n(out, 512, 1.f);
    AyBlockV2 block{sizeof(AyBlockV2), 256, 0, nullptr, out, &invalid, 1, 0};
    VERIFY(api.process(a.handle, &block) == AY_INVALID &&
           std::all_of(out, out + 512, [](float x) { return x == 0; }));
    std::cout << "A4 at " << rate << " Hz: " << crossings << " Hz and 5 block sizes OK\n";
}
void testLocal(const AyPluginV2& api, const std::filesystem::path& file) {
    auto soundfont = Font::load(file);
    auto bank = media(soundfont->bytes());
    Instrument synth(api, 48000);
    VERIFY(api.bind(synth.handle, &bank) == AY_OK);
    size_t played = 0;
    for (auto& patch : soundfont->presets()) {
        synth.set(preset, float(patch.bank * 128 + patch.program));
        auto note = on;
        note.value = float(std::clamp(60, patch.zones[0].keyLo, patch.zones[0].keyHi));
        note.velocity = patch.zones[0].velHi / 127.f;
        if (peak(render(synth, 20000, 256, {note})) > 1e-6)
            ++played;
    }
    std::cout << "Programs: " << soundfont->presets().size() << ", nonzero previews: " << played << '\n';
    VERIFY(played > 0);
}
} // namespace
int main(int argc, char** argv) try {
    VERIFY(argc >= 3);
    Module m(std::filesystem::path(argv[1]) / MODULE_NAME);
    auto entry = m.get<AyEntryV2>("ayaori_plugin_v2");
    VERIFY(!entry(0));
    const auto* api = entry(2);
    VERIFY(api && api->size == sizeof(*api) && !std::strcmp(api->id, moduleID) && api->bind);
    VERIFY(!api->create(7999) && !api->create(192001));
    if (!std::strcmp(argv[2], "identity"))
        identity(*api);
    else if (!std::strcmp(argv[2], "fixture")) {
        VERIFY(argc == 4 && !std::filesystem::exists(argv[3]) && !std::filesystem::is_symlink(argv[3]));
        const auto font = ayaori::devices::factoryBank();
        std::ofstream out(argv[3], std::ios::binary);
        VERIFY(out.write(reinterpret_cast<const char*>(font.data()), std::streamsize(font.size())));
        out.close();
        VERIFY(out);
    } else if (!std::strcmp(argv[2], "local")) {
        VERIFY(argc == 4);
        testLocal(*api, argv[3]);
    } else
        timing(*api, unsigned(std::stoul(argv[2])));
    return 0;
} catch (std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
