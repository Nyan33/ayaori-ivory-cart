// SPDX-License-Identifier: AGPL-3.0-only
#include "scene.hpp"
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ivory::ui {
namespace {
constexpr float yawC = .980955f, yawS = .194234f, pitchC = .909236f, pitchS = .416281f;
constexpr float pivot[]{-78, -31, 31, 78};
constexpr Vec eye{-yawS * pitchC, -yawC* pitchC, pitchS};
float sq(float a) {
    return a * a;
}
float clamp(float a) {
    return std::clamp(a, 0.f, 1.f);
}
float beam(float a) {
    return 1.f / (1.f + sq(a));
}
float smooth(float v) {
    const float x = clamp(v);
    return x * x * (3 - 2 * x);
}
float warp(float x) {
    return 12.35f * std::exp(-sq(x / 65));
}
Vec normalized(Vec v) {
    return v * (1 / std::sqrt(std::max(.000001f, v.dot(v))));
}
float hash(float u, float v) {
    uint32_t s = uint32_t(int(std::floor(u))) * 0x9e3779b9u ^ uint32_t(int(std::floor(v))) * 0x27d4eb2du;
    s ^= s >> 15;
    s *= 0x846ca68bu;
    s ^= s >> 16;
    return float(s >> 9u) * (1.f / 8388608.f);
}
float roundDistance(float x, float y, float a, float b, float radius) {
    x = std::abs(x) - a + radius;
    y = std::abs(y) - b + radius;
    return std::sqrt(sq(std::max(x, 0.f)) + sq(std::max(y, 0.f))) + std::min(std::max(x, y), 0.f) - radius;
}
int encode(float a) {
    a = std::max(0.f, a);
    // A soft shoulder preserves the broad warm/cool highlights on the paper.
    if (a > .68f)
        a = .68f + .32f * (a - .68f) / (.32f + a - .68f);
    return std::clamp(int(256.f * std::sqrt(a) + .5f), 0, 255);
}
enum Finish {
    obsidian,
    bottom,
    recess,
    rim,
    graphite,
    knurl,
    face,
    window,
    paper,
    embossed,
    shell,
    gutter,
    ice,
    arctic,
    bezel,
    cloth,
    cross,
    ink,
    oak,
    wall,
    wire,
    foliage,
    stoneware,
    soil
};
// Project the actual canopy into a warm lamp's light space, not screen space.
// Every surface, including moving parts, samples the same soft occlusion field.
// The cold fill remains visible where the broad key is blocked.
constexpr Vec lamp{340, -75, 355};
constexpr int extent = 512;
QPointF lampSpace(Vec p) {
    const auto t = (lamp.z - 49.f) / (lamp.z - p.z);
    return {extent * .5f + lamp.x + (p.x - lamp.x) * t, extent * .5f + lamp.y + (p.y - lamp.y) * t};
}
std::vector<float> canopy(const Model& model) {
    QImage field(extent, extent, QImage::Format_RGB32);
    if (field.isNull())
        throw std::bad_alloc();
    field.fill(Qt::black);
    QPainter painter(&field);
    painter.setBrush(Qt::white);
    painter.setPen(Qt::NoPen);
    for (const auto& part : model.chunks[plant]) {
        for (size_t i = 0; i < part.indices.size(); i += 3) {
            const auto a = part.position[part.indices[i]], b = part.position[part.indices[i + 1]],
                       c = part.position[part.indices[i + 2]];
            if (std::max({a.z, b.z, c.z}) >= lamp.z - 16.f)
                continue;
            const QPointF polygon[] = {lampSpace(a), lampSpace(b), lampSpace(c)};
            painter.drawConvexPolygon(polygon, 3);
        }
    }
    painter.end();
    std::vector<float> mask(size_t(extent) * extent), temp(mask.size());
    for (int y = 0; y < extent; ++y)
        for (int x = 0; x < extent; ++x)
            mask[y * extent + x] = float(qRed(field.pixel(x, y))) / 255.f;
    // Three separable boxes approximate a soft penumbra, in world millimetres.
    for (const int radius : {2, 3, 3}) {
        for (int dir = 0; dir < 2; ++dir) {
            const int stride = dir ? extent : 1, line = dir ? 1 : extent;
            for (int y = 0; y < extent; ++y) {
                const int start = y * line;
                float sum = 0;
                for (int i = 0; i < radius; ++i)
                    sum += mask[start + i * stride];
                for (int x = 0; x < extent; ++x) {
                    if (x + radius < extent)
                        sum += mask[start + (x + radius) * stride];
                    if (x > radius)
                        sum -= mask[start + (x - radius - 1) * stride];
                    temp[start + x * stride] = clamp(sum / float(2 * radius + 1));
                }
            }
            mask.swap(temp);
        }
    }
    return mask;
}
float lightMask(const std::vector<float>& mask, Vec p) {
    if (p.z > lamp.z - 16.f)
        return 0;
    const auto uv = lampSpace(p);
    const int u = int(uv.x()), v = int(uv.y());
    if (u < 0 || u >= extent - 1 || v < 0 || v >= extent - 1)
        return 0;
    const float x = float(uv.x() - u), y = float(uv.y() - v);
    auto* a = &mask[v * extent + u];
    return (a[0] * (1 - x) + a[1] * x) * (1 - y) + (a[extent] * (1 - x) + a[extent + 1] * x) * y;
}
QRgb shade(Vec p, Vec n, const Material& m, Piece object, const std::vector<float>& mask) {
    n = normalized(n);
    const float x = p.x, y = p.y, z = p.z;
    const float noise = hash(x * 5.71f + z * 2.7f, y * 6.43f + z * 4.12f) - .5f;
    const float shade = object == plant || m.index == wall ? 0 : lightMask(mask, p);
    const float key = beam((x - 137) / 177) * beam((y - 28) / 220) * (1 - .94f * shade);
    const float fill = beam((x + 120) / 139) * beam((y - 42) / 188);
    Vec light{};
    if (m.index == foliage) {
        const auto lit = std::abs(n.dot(normalized(lamp - p)));
        const float glaze = .018f + .12f * beam((n.z - .86f) / .095f) * beam((n.x + .19f) / .37f);
        const float striae = 1.f + .055f * noise + .027f * std::sin((x + y - z) * 3.24f);
        light =
            (m.base * Vec{1.38f, 1.19f, .86f} * (.45f + .87f * lit) + Vec{.65f, .91f, .64f} * glaze) * striae;
    } else if (m.index == stoneware) {
        const float band = .026f * std::sin(z * 1.72f + x * .012f);
        const float tint = .22f + .27f * smooth(z / 32.f) + .17f * clamp(n.z) + .08f * noise + band;
        light = m.base * (tint + clamp(n.dot({-.2f, -.5f, .3f})) * .48f);
    } else if (m.index == wall) {
        light = Vec{.055f, .054f, .075f} +
                Vec{.32f, .187f, .104f} * (beam((x - 76) / 156) * beam((z - 133) / 102)) +
                Vec{.032f, .037f, .075f} * beam((x + 125) / 70);
        light = light * (.48f + .52f * smooth(z / 74)) * (1 + .045f * noise);
    } else if (m.index == oak) {
        const float u = x + .048f * y;
        const float v = y + .30f * std::sin(x * .094f + y * .009f) + 1.2f * std::sin(x * .026f + y * .084f) +
                        .6f * std::sin(x * .042f);
        const float broad = std::sin(v * .62f + std::sin(v * .17f + u * .012f));
        const float fig = std::sin(v * 3.48f + .92f * std::sin(v * .8f)) + .42f * std::sin(v * 9.f);
        const float grain =
            .095f * broad + .035f * fig + .13f * (hash(u * .062f, v * 3.2f) - .5f) + .07f * noise;
        const float d = roundDistance(x, y - (y < 0 ? warp(x) : 0), 127, 85, 23);
        const float occlusion = .14f + .53f * smooth((d + 4) / 13) + .33f * smooth((d + 12) / 35);
        const float cable = beam((y - 94 - .2f * (x - 140)) / 3.5f) * smooth((x - 120) / 13);
        const auto diff = Vec{.45f, .40f, .38f} + Vec{1.15f, .84f, .57f} * key + Vec{.28f, .29f, .42f} * fill;
        const auto sheen = Vec{.063f, .039f, .024f} * beam((x - 100) / 98) * beam((y + 99) / 24);
        light = (m.base * diff * (1 + grain) + sheen + Vec{.014f, .011f, .023f} * fill) *
                (occlusion * (1 - .5f * cable) * (.28f + .72f * clamp(n.z)));
    } else {
        const float front = clamp(-n.y);
        float occlusion = 1;
        if (object == cabinet) {
            if (z >= 48.9f && z < 49.18f && n.z > .84f) {
                const float slot = roundDistance(x, y - 37, 57, 12, 6);
                const float pak = roundDistance(x, y + 8, 26, 18, 4.3f);
                const float lcd = roundDistance(x, y + 43, 42, 12, 4.2f);
                const float column = roundDistance(x + 8, y - 29, 52, 10, 6);
                occlusion *= .47f + .53f * smooth(std::min({slot, pak, lcd}) / 4.5f);
                occlusion *= .57f + .43f * smooth((column + 4) / 23);
                occlusion *= .8f + .2f * smooth((pak + 3) / 12);
            }
            if (y < -61 && z < 48) {
                float c = std::min(std::abs(std::abs(x) - 78), std::abs(std::abs(x) - 31));
                occlusion *= .62f + .38f * smooth((std::sqrt(sq(c) + sq(z - 32)) - 8) / 8);
                occlusion *= .76f + .24f * smooth(std::abs(z - 19) / 5);
            }
            occlusion *= .45f + .55f * smooth(z / 11);
        } else if (object == cartridge)
            occlusion *= .42f + .58f * smooth((z - 47) / 14);
        const auto warm = Vec{1.f, .72f, .45f}, cool = Vec{.47f, .68f, 1.f};
        const auto ambient = Vec{.33f, .336f, .36f} + Vec{.34f, .327f, .305f} * front;
        const auto diffuse = ambient + warm * (1.04f * key * clamp(n.dot({.67f, -.2f, .71f}))) +
                             cool * (.85f * fill * clamp(n.dot({-.70f, .18f, .69f})));
        const float view = clamp(n.dot(eye));
        const auto r = n * (view * 2) - eye;
        const float rough = m.rough;
        const float glint = beam((r.z - .71f + .16f * r.x) / (.019f + .25f * rough));
        const float strip = beam((r.x + .63f + .14f * r.y) / (.026f + .13f * rough));
        const float frontBand = beam((r.z - .30f - .35f * r.x + .1f * x / 121) / (.045f + .27f * rough));
        const float rim = beam((r.x - .84f - .07f * r.z) / (.046f + .18f * rough));
        const float gradient = beam((x - y * .18f - 111) / 45) * beam((y - 15) / 90);
        const float spec = (1 - .81f * rough) * (.024f + .056f * sq(1 - view) + m.metal * .21f);
        const float texture = (m.index <= face || m.index == shell || m.index == arctic) ? .13f : .035f;
        const float grain = 1 + texture * noise;
        Vec box = warm * (key * (.29f + 1.12f * glint + .93f * rim) + n.z * gradient * .66f) +
                  cool * (fill * (.38f + 1.67f * strip + .34f * glint) + .36f * n.z * beam((x + 124) / 42)) +
                  Vec{1, .994f, .95f} * (front * (.18f + .91f * frontBand));
        if (m.index == recess || m.index == ink)
            box = box * .25f;
        light = (m.base * diffuse + box * spec) * (occlusion * grain);
        if (m.index == window)
            light = Vec{.0009f, .0024f, .0057f} + Vec{.003f, .006f, .009f} * beam((x + 1.5f * y - 17) / 12);
        if (m.index == ice)
            light = light + Vec{.06f, .19f, .22f};
    }
    // Indirect warm light is also reduced, but the cool room remains.
    light = light * Vec{1 - .27f * shade, 1 - .21f * shade, 1 - .12f * shade};
    return qRgb(encode(light.x), encode(light.y), encode(light.z));
}
} // namespace
Scene::Scene(Model m) : model(std::move(m)), leafMask(canopy(model)) {}
Vec Scene::project(Vec p) {
    const float x = yawC * p.x - yawS * p.y, y = yawS * p.x + yawC * p.y;
    return {480 + 3.1f * x, 419 - 3.1f * (y * pitchS + p.z * pitchC), p.z * pitchS - y * pitchC};
}
QPointF Scene::map(Vec p) {
    const auto r = project(p);
    return {r.x, r.y};
}
QPointF Scene::knob(int i) {
    return map({pivot[i], -96.3f + warp(pivot[i]), 32});
}
void Scene::draw(QImage& frame, Piece part, const Pose& pose) {
    const float scale = w / 960.f;
    float c = 1, s = 0, axis = 0;
    Vec offset{};
    if (part >= dial1 && part <= dial4) {
        int i = int(part) - int(dial1);
        const auto angle = 4.712389f * (pose.levels[i] - .5f);
        c = std::cos(angle);
        s = std::sin(angle);
        axis = pivot[i];
    } else if (part == cartridge)
        offset = {0, pose.card * .125f, pose.card};
    else if (part == expansion)
        offset = {0, 0, pose.pak};
    auto turn = [&](Vec p) { return Vec{p.x * c + p.z * s, p.y, p.z * c - p.x * s}; };
    const Vec origin{axis, 0, 32};
    auto* out = reinterpret_cast<QRgb*>(frame.bits());
    if (!out)
        throw std::bad_alloc();
    Surface* surface = nullptr;
    float key = 0;
    if (part >= cartridge && part <= dial4) {
        surface = &surfaces[int(part) - int(cartridge)];
        if (part == cartridge)
            key = pose.card;
        else if (part == expansion)
            key = pose.pak;
        else
            key = pose.levels[int(part) - int(dial1)];
        if (surface->key == key) {
            for (const auto& sample : surface->samples) {
                if (sample.depth < depth[sample.index])
                    continue;
                out[sample.index] = sample.color;
                depth[sample.index] = sample.depth;
            }
            return;
        }
        surface->key = -1;
        surface->samples.clear();
    }
    for (const auto& section : model.chunks[part]) {
        vertices.resize(section.position.size());
        for (size_t i = 0; i < vertices.size(); ++i) {
            const auto p = origin + turn(section.position[i] - origin) + offset;
            auto projected = project(p);
            projected.x *= scale;
            projected.y *= scale;
            vertices[i] = {projected, p, turn(section.normal[i])};
        }
        for (size_t i = 0; i < section.indices.size(); i += 3) {
            const auto& a = vertices[section.indices[i]];
            const auto& b = vertices[section.indices[i + 1]];
            const auto& c0 = vertices[section.indices[i + 2]];
            const auto u = b.pixel - a.pixel, v = c0.pixel - a.pixel;
            const float area = u.x * v.y - u.y * v.x;
            if (area >= -.00001f)
                continue;
            int minX = std::max(0, int(std::floor(std::min({a.pixel.x, b.pixel.x, c0.pixel.x}))));
            int minY = std::max(0, int(std::floor(std::min({a.pixel.y, b.pixel.y, c0.pixel.y}))));
            int maxX = std::min(w - 1, int(std::ceil(std::max({a.pixel.x, b.pixel.x, c0.pixel.x}))));
            int maxY = std::min(h - 1, int(std::ceil(std::max({a.pixel.y, b.pixel.y, c0.pixel.y}))));
            const auto inv = 1.f / area;
            for (int y = minY; y <= maxY; ++y) {
                const float dy = y + .5f - a.pixel.y;
                for (int x = minX; x <= maxX; ++x) {
                    const float dx = x + .5f - a.pixel.x;
                    const float j = (dx * v.y - dy * v.x) * inv, k = (dy * u.x - dx * u.y) * inv;
                    if (j < -.00001f || k < -.00001f || j + k > 1.00001f)
                        continue;
                    const float d = a.pixel.z + j * u.z + k * v.z;
                    const int pixel = y * w + x;
                    if (d < (surface ? staticZ[pixel] : depth[pixel]))
                        continue;
                    const auto p = a.point * (1 - j - k) + b.point * j + c0.point * k;
                    const auto n = a.normal * (1 - j - k) + b.normal * j + c0.normal * k;
                    const auto color = shade(p, n, section.finish, part, leafMask);
                    if (surface)
                        surface->samples.push_back({pixel, d, color});
                    if (d >= depth[pixel]) {
                        depth[pixel] = d;
                        out[pixel] = color;
                    }
                }
            }
        }
    }
    if (surface)
        surface->key = key;
}
QImage Scene::render(int renderWidth, const Pose& pose, bool blur) {
    if (renderWidth < 160 || renderWidth > 3072)
        throw std::invalid_argument("3D viewport width");
    if (w != renderWidth) {
        for (auto& cache : surfaces)
            cache.key = -1;
        w = renderWidth;
        h = (w * 5 + 4) / 8;
        stage = QImage(w, h, QImage::Format_RGB32);
        if (stage.isNull())
            throw std::bad_alloc();
        stage.fill(qRgb(40, 37, 43));
        depth.assign(size_t(w) * h, -9999.f);
        draw(stage, cabinet, {});
        draw(stage, room, {});
        draw(stage, plant, {});
        staticZ = depth;
    }
    auto frame = stage.copy();
    if (frame.isNull())
        throw std::bad_alloc();
    depth = staticZ;
    for (int i = 0; i < 4; ++i)
        draw(frame, Piece(dial1 + i), pose);
    const Piece foreground = pose.pak > 0 ? expansion : cartridge;
    draw(frame, foreground == cartridge ? expansion : cartridge, pose);
    if (blur) {
        frame = frame
                    .scaled(std::max(20, w / 14), std::max(12, h / 14), Qt::IgnoreAspectRatio,
                            Qt::SmoothTransformation)
                    .scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QPainter p(&frame);
        p.fillRect(frame.rect(), QColor(8, 15, 28, 149));
    }
    draw(frame, foreground, pose);
    return frame;
}
} // namespace ivory::ui
