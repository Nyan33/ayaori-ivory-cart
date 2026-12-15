// SPDX-License-Identifier: AGPL-3.0-only
#include "scene.hpp"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>
#include <bit>
#include <cmath>
#include <stdexcept>
namespace ivory::ui {
namespace {
void require(bool v) {
    if (!v)
        throw std::invalid_argument("Ivory Cart: check the matching 3D resource");
}
uint32_t word(const uint8_t* p) {
    return qFromLittleEndian<uint32_t>(p);
}
float number(const uint8_t* p) {
    const auto value = std::bit_cast<float>(word(p));
    require(std::isfinite(value) && std::abs(value) < 2);
    return value;
}
Vec read(const uint8_t* p) {
    return {number(p), -number(p + 8), number(p + 4)};
}
} // namespace
Model Model::load(const uint8_t* src, uint32_t bytes) {
    // Decode only the signed-off, self-contained mesh profile, never arbitrary
    // models or external buffer URIs. The checksum is not an authenticity claim.
    require(src && bytes >= 32 && bytes <= 8u * 1024 * 1024 && word(src) == 0x46546c67u &&
            word(src + 4) == 2 && word(src + 8) == bytes);
    const auto content = QByteArrayView(reinterpret_cast<const char*>(src), bytes);
    require(QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex() == IVORY_SHA256);
    const auto size = word(src + 12);
    require(size < bytes - 28 && word(src + 16) == 0x4e4f534au);
    const auto root =
        QJsonDocument::fromJson(QByteArray::fromRawData(content.data() + 20, int(size))).object();
    const auto* payload = src + 28 + size;
    const auto limit = bytes - 28 - size;
    require(word(payload - 8) == limit && word(payload - 4) == 0x004e4942u);
    const auto nodes = root["nodes"].toArray(), meshes = root["meshes"].toArray();
    const auto materials = root["materials"].toArray(), buffers = root["buffers"].toArray();
    const auto accessors = root["accessors"].toArray(), views = root["bufferViews"].toArray();
    require(buffers.size() == 1 && !buffers.at(0).toObject().contains("uri") && nodes.size() == pieces &&
            meshes.size() == pieces);
    auto slice = [&](int i, bool index) {
        require(i >= 0 && i < accessors.size());
        const auto ac = accessors.at(i).toObject();
        require(!ac.contains("sparse") && ac["byteOffset"].toInt() == 0 &&
                ac["componentType"].toInt() == (index ? 5125 : 5126) &&
                ac["type"].toString() == (index ? "SCALAR" : "VEC3"));
        const int view = ac["bufferView"].toInt(-1), n = ac["count"].toInt(-1);
        require(view >= 0 && view < views.size() && n > 0 && n <= 500000);
        const auto v = views.at(view).toObject();
        const int offset = v["byteOffset"].toInt(-1), len = v["byteLength"].toInt(-1);
        require(v["buffer"].toInt(-1) == 0 && !v.contains("byteStride") && offset >= 0 &&
                len == (index ? 4 : 12) * n && unsigned(offset) <= limit &&
                unsigned(len) <= limit - unsigned(offset));
        return std::pair{payload + offset, n};
    };
    constexpr const char* names[] = {"Console", "Cartridge", "Expansion", "Volume", "Pan",
                                     "Cutoff",  "Resonance", "Studio",    "Plant"};
    Model out;
    for (int node = 0; node < pieces; ++node) {
        const auto item = nodes.at(node).toObject();
        require(item["mesh"].toInt(-1) == node && item["name"].toString() == names[node] && item.size() == 2);
        for (auto raw : meshes.at(node).toObject().value("primitives").toArray()) {
            const auto group = raw.toObject(), attrs = group["attributes"].toObject();
            auto [p, n] = slice(attrs["POSITION"].toInt(-1), false);
            auto [q, normals] = slice(attrs["NORMAL"].toInt(-1), false);
            auto [t, indices] = slice(group["indices"].toInt(-1), true);
            require(group["mode"].toInt(-1) == 4 && n == normals && indices % 3 == 0);
            const int index = group["material"].toInt(-1);
            require(index >= 0 && index < materials.size());
            const auto mat = materials.at(index).toObject().value("pbrMetallicRoughness").toObject();
            const auto base = mat["baseColorFactor"].toArray();
            require(base.size() == 4);
            auto& g = out.chunks[node].emplace_back();
            g.finish = {{float(base[0].toDouble()), float(base[1].toDouble()), float(base[2].toDouble())},
                        float(mat["metallicFactor"].toDouble()),
                        float(mat["roughnessFactor"].toDouble()),
                        index};
            g.position.reserve(n);
            g.normal.reserve(n);
            g.indices.reserve(indices);
            for (int j = 0; j < n; ++j, p += 12, q += 12) {
                g.position.push_back(read(p) * 1000.f);
                g.normal.push_back(read(q));
            }
            for (int j = 0; j < indices; ++j, t += 4) {
                auto idx = word(t);
                require(idx < unsigned(n));
                g.indices.push_back(idx);
            }
        }
        require(!out.chunks[node].empty());
    }
    return out;
}
} // namespace ivory::ui
