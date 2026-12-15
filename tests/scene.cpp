// SPDX-License-Identifier: AGPL-3.0-only
#include "ui/scene.hpp"
#include <QFile>
#include <iostream>
using namespace ivory::ui;
int main(int argc, char** argv) try {
    if (argc < 2)
        return 2;
    QFile source(argv[1]);
    if (!source.open(QIODevice::ReadOnly))
        return 3;
    auto bytes = source.readAll();
    auto load = [&] {
        return Model::load(reinterpret_cast<const uint8_t*>(bytes.constData()), uint32_t(bytes.size()));
    };
    Scene scene(load());
    bytes[77] ^= 1;
    try {
        load();
        return 4;
    } catch (const std::invalid_argument&) {
    }
    bytes[77] ^= 1;
    Pose pose{0, 0, {.8f, .5f, 1, 0}};
    auto render = [&](bool blur) {
        return scene.render(1920, pose, blur)
            .scaled(960, 600, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    auto idle = render(false);
    if (idle.isNull())
        return 5;
    if (argc == 3 && !idle.save(QString::fromUtf8(argv[2])))
        return 6;
    // Remove the canopy only. The right edge should lose its leaves, and
    // the console should lose a real projected shadow, not a screen overlay.
    auto absent = load();
    absent.chunks[plant].clear();
    Scene control(std::move(absent));
    auto plain =
        control.render(1920, pose, false).scaled(960, 600, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    int darker = 0, leaves = 0;
    for (int y = 0; y < 320; ++y)
        for (int x = 630; x < 960; ++x) {
            auto a = idle.pixel(x, y), b = plain.pixel(x, y);
            if (x < 799 && y > 178 && y < 278 && qGray(b) - qGray(a) > 6)
                ++darker;
            if (x > 765 && y < 160 && qGreen(a) > qRed(a) + 14 && a != b)
                ++leaves;
        }
    std::cout << darker << " shaded samples, " << leaves << " plant samples; ";
    if (darker < 500 || leaves < 600 || leaves > 13500)
        return 11;
    auto changed = [&] {
        auto image = render(false);
        int n = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                n += idle.pixel(x, y) != image.pixel(x, y);
        std::cout << n << ' ';
        return n;
    };
    pose.card = 31;
    if (changed() < 10000)
        return 7;
    pose.card = 0;
    pose.pak = 29;
    if (changed() < 4000)
        return 8;
    pose.pak = 0;
    for (int i = 0; i < 4; ++i) {
        auto old = pose.levels[i];
        pose.levels[i] = .15f;
        if (changed() < 16)
            return 9;
        pose.levels[i] = old;
    }
    if (render(true) == idle || render(false) != idle)
        return 10;
    std::cout << "all six moving meshes and composite OK\n";
    return 0;
} catch (std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
