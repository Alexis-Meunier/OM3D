#include "Terrain.h"

#include <glm/gtc/noise.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace OM3D {

static float generate_height(glm::vec2 p, float size) {
    float height = 0.0f;
    float amplitude = 5.0f;
    float frequency = 1.0f / 70.0f;
    for(u32 i = 0; i != 4; ++i) {
        height += glm::perlin(p * frequency + glm::vec2(17.3f, 5.7f) * float(i + 1)) * amplitude;
        amplitude *= 0.35f;
        frequency *= 2.1f;
    }

    const float border = glm::smoothstep(0.55f, 1.0f, glm::length(p) / (size * 0.5f));
    return height + border * 9.0f;
}

Terrain::Terrain(float size, u32 resolution) : _size(size), _resolution(resolution) {
    ALWAYS_ASSERT(resolution >= 2, "Terrain resolution is too small");

    _heights.resize(size_t(resolution) * resolution);
    for(u32 y = 0; y != resolution; ++y) {
        for(u32 x = 0; x != resolution; ++x) {
            const glm::vec2 xz = (glm::vec2(x, y) / float(resolution - 1) - 0.5f) * size;
            _heights[y * resolution + x] = generate_height(xz, size);
        }
    }

    TextureData data;
    data.format = ImageFormat::R32_FLOAT;
    data.size = glm::uvec2(resolution);
    data.data = std::make_unique<u8[]>(_heights.size() * sizeof(float));
    std::memcpy(data.data.get(), _heights.data(), _heights.size() * sizeof(float));
    _heightmap = Texture(data);
}

float Terrain::size() const {
    return _size;
}

const Texture& Terrain::heightmap() const {
    return _heightmap;
}

float Terrain::texel(u32 x, u32 y) const {
    return _heights[std::min(y, _resolution - 1) * _resolution + std::min(x, _resolution - 1)];
}

glm::vec2 Terrain::to_texel(glm::vec2 xz) const {
    return glm::clamp(xz / _size + 0.5f, 0.0f, 1.0f) * float(_resolution - 1);
}

float Terrain::height(glm::vec2 xz) const {
    const glm::vec2 p = to_texel(xz);
    const glm::uvec2 i = glm::uvec2(p);
    const glm::vec2 f = p - glm::vec2(i);
    return glm::mix(
        glm::mix(texel(i.x, i.y), texel(i.x + 1, i.y), f.x),
        glm::mix(texel(i.x, i.y + 1), texel(i.x + 1, i.y + 1), f.x),
        f.y
    );
}

glm::vec2 Terrain::height_range(glm::vec2 min, glm::vec2 max) const {
    const glm::uvec2 begin = glm::uvec2(to_texel(min));
    const glm::uvec2 end = glm::uvec2(glm::ceil(to_texel(max)));

    glm::vec2 range = glm::vec2(texel(begin.x, begin.y));
    for(u32 y = begin.y; y <= end.y; ++y) {
        for(u32 x = begin.x; x <= end.x; ++x) {
            range.x = std::min(range.x, texel(x, y));
            range.y = std::max(range.y, texel(x, y));
        }
    }
    return range;
}

SceneObject Terrain::create_object() const {
    MeshData mesh;
    mesh.vertices.reserve(_heights.size());
    mesh.indices.reserve(size_t(_resolution - 1) * (_resolution - 1) * 6);

    const float step = _size / float(_resolution - 1);
    for(u32 y = 0; y != _resolution; ++y) {
        for(u32 x = 0; x != _resolution; ++x) {
            const glm::vec2 xz = glm::vec2(x, y) * step - _size * 0.5f;

            Vertex& vertex = mesh.vertices.emplace_back();
            vertex.position = glm::vec3(xz.x, texel(x, y), xz.y);
            vertex.normal = glm::normalize(glm::vec3(
                height(xz - glm::vec2(step, 0.0f)) - height(xz + glm::vec2(step, 0.0f)),
                2.0f * step,
                height(xz - glm::vec2(0.0f, step)) - height(xz + glm::vec2(0.0f, step))
            ));
            vertex.uv = xz;
            vertex.tangent_bitangent_sign = glm::vec4(glm::normalize(glm::cross(vertex.normal, glm::vec3(0.0f, 0.0f, 1.0f))), 1.0f);

            const float variation = glm::perlin(xz * 0.4f) * 0.5f + 0.5f;
            vertex.color = glm::mix(glm::vec3(0.018f, 0.032f, 0.006f), glm::vec3(0.035f, 0.036f, 0.012f), variation);
        }
    }

    for(u32 y = 0; y + 1 != _resolution; ++y) {
        for(u32 x = 0; x + 1 != _resolution; ++x) {
            const u32 i = y * _resolution + x;
            for(const u32 index : {i, i + _resolution, i + 1, i + 1, i + _resolution, i + _resolution + 1}) {
                mesh.indices.push_back(index);
            }
        }
    }

    auto material = std::make_shared<Material>(Material::textured_pbr_material());
    material->set_stored_uniform(HASH("base_color_factor"), glm::vec3(1.0f));
    material->set_stored_uniform(HASH("metal_rough_factor"), glm::vec2(0.0f, 1.5f));
    material->set_stored_uniform(HASH("emissive_factor"), glm::vec3(0.0f));

    return SceneObject(std::make_shared<StaticMesh>(mesh), std::move(material));
}

}
