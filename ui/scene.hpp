// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <QImage>
#include <QPointF>
#include <QString>
#include <array>
#include <vector>
#include <cstdint>

namespace ivory::ui {
struct Vec {
    float x{}, y{}, z{};
    Vec operator+(Vec p) const { return {x + p.x, y + p.y, z + p.z}; }
    Vec operator-(Vec p) const { return {x - p.x, y - p.y, z - p.z}; }
    Vec operator*(Vec p) const { return {x * p.x, y * p.y, z * p.z}; }
    Vec operator*(float f) const { return {x * f, y * f, z * f}; }
    float dot(Vec p) const { return x * p.x + y * p.y + z * p.z; }
};
struct Material {
    Vec base;
    float metal{}, rough{};
    int index{};
};
struct Section {
    Material finish;
    std::vector<Vec> position, normal;
    std::vector<uint32_t> indices;
};
enum Piece { cabinet, cartridge, expansion, dial1, dial2, dial3, dial4, room, plant, pieces };
struct Model {
    std::array<std::vector<Section>, pieces> chunks;
    static Model load(const uint8_t* src, uint32_t bytes);
};
struct Pose {
    float card{}, pak{}; // millimetres of travel
    std::array<float, 4> levels{};
};
struct Scene {
    explicit Scene(Model m);
    // Hit targets and LCD use the very same projection as the meshes.
    static Vec project(Vec point);
    static QPointF knob(int i);
    static QPointF map(Vec p);
    static constexpr int width = 960, height = 600;
    QImage render(int renderWidth, const Pose&, bool blur = false);

  private:
    struct Vertex {
        Vec pixel, point, normal;
    };
    struct Pixel {
        int index;
        float depth;
        QRgb color;
    };
    struct Surface {
        float key = -1;
        std::vector<Pixel> samples;
    };
    // These are projected samples, not flat images. A lifted Pak can pass
    // in front of the cartridge without invalidating the cartridge cache.
    std::array<Surface, 6> surfaces;
    Model model;
    std::vector<Vertex> vertices;
    std::vector<float> staticZ, depth, leafMask;
    QImage stage;
    int w{}, h{};
    void draw(QImage& frame, Piece part, const Pose& pose);
};
} // namespace ivory::ui
