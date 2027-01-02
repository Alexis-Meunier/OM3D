#include "Grass.h"

#include <TimestampQuery.h>

#include <glad/gl.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace OM3D {

static constexpr u32 tiles_per_side = 32;

// 15 and 7 vertices per blade: same LODs as Ghost of Tsushima
static constexpr u32 high_lod_segments = 7;
static constexpr u32 low_lod_segments = 3;

static constexpr u32 params_binding = 2;
static constexpr u32 tiles_binding = 2;
static constexpr u32 visible_tiles_binding = 3;
static constexpr u32 blades_binding = 4;
static constexpr u32 indirect_binding = 5;

static_assert(sizeof(shader::GrassBlade) == 64);
static_assert(sizeof(shader::GrassTile) == 16);
static_assert(sizeof(shader::GrassIndirect) == 48);
static_assert(sizeof(shader::GrassParams) % 16 == 0);

static constexpr u32 strip_vertex_count(u32 segments) {
    return segments * 2 + 1;
}

Grass::Grass(const Terrain& terrain) :
    _terrain(&terrain),
    _tile_count(tiles_per_side * tiles_per_side),
    _tiles_program(Program::from_file("grass_tiles.comp")),
    _blades_program(Program::from_file("grass_blades.comp")),
    _draw_program(Program::from_files("grass_g_buffer.frag", "grass.vert")),
    _params(nullptr, 1),
    _visible_tiles(nullptr, _tile_count),
    _indirect(nullptr, 1) {

    const float tile_size = terrain.size() / float(tiles_per_side);

    std::vector<shader::GrassTile> tiles;
    for(u32 y = 0; y != tiles_per_side; ++y) {
        for(u32 x = 0; x != tiles_per_side; ++x) {
            shader::GrassTile& tile = tiles.emplace_back();
            tile.origin = glm::vec2(x, y) * tile_size - terrain.size() * 0.5f;

            const glm::vec2 range = terrain.height_range(tile.origin, tile.origin + tile_size);
            tile.min_y = range.x;
            tile.max_y = range.y;
        }
    }
    _tiles = TypedBuffer<shader::GrassTile>(tiles);

    const shader::GrassIndirect zero = {};
    for(auto& buffer : _readback) {
        buffer = TypedBuffer<shader::GrassIndirect>(&zero, 1);
    }
}

GrassSettings& Grass::settings() {
    return _settings;
}

const GrassStats& Grass::stats() const {
    return _stats;
}

void Grass::update(float delta_time) {
    const float angle = glm::radians(_settings.wind_angle);
    _time += delta_time;
    _wind_offset += glm::vec2(std::cos(angle), std::sin(angle)) * _settings.wind_speed * delta_time;
}

void Grass::allocate_blades() {
    _settings.groups_per_side = std::max(_settings.groups_per_side, 1u);
    if(_allocated_groups_per_side == _settings.groups_per_side) {
        return;
    }
    _allocated_groups_per_side = _settings.groups_per_side;

    const u32 blades_per_side = _settings.groups_per_side * 8;
    _stats.total_blades = _tile_count * blades_per_side * blades_per_side;

    i64 max_size = 0;
    glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &max_size);
    _blade_capacity = u32(std::min(u64(_stats.total_blades), u64(max_size) / sizeof(shader::GrassBlade)));

    _blades = TypedBuffer<shader::GrassBlade>(nullptr, _blade_capacity);
}

void Grass::read_stats() {
    shader::GrassIndirect result = {};
    _readback[_frame % readback_latency].read(&result, sizeof(result));

    _stats.visible_tiles = result.group_count_x;
    _stats.high_lod_blades = result.high_instance_count;
    _stats.low_lod_blades = result.low_instance_count;
}

void Grass::generate(const Camera& camera, u32 screen_height) {
    PROFILE_GPU("Grass generation");

    allocate_blades();
    read_stats();

    {
        const Frustum frustum = camera.build_frustum();
        const float wind_angle = glm::radians(_settings.wind_angle);

        shader::GrassParams params = {};
        params.view_proj = camera.view_proj_matrix();
        params.frustum[0] = glm::vec4(frustum._near_normal, 0.0f);
        params.frustum[1] = glm::vec4(frustum._top_normal, 0.0f);
        params.frustum[2] = glm::vec4(frustum._bottom_normal, 0.0f);
        params.frustum[3] = glm::vec4(frustum._right_normal, 0.0f);
        params.frustum[4] = glm::vec4(frustum._left_normal, 0.0f);
        params.camera_pos = camera.position();
        params.time = _time;
        params.terrain_size = _terrain->size();
        params.tile_size = _terrain->size() / float(tiles_per_side);
        params.tile_count = _tile_count;
        params.groups_per_side = _settings.groups_per_side;
        params.lod_distance = _settings.lod_distance;
        params.density_start = _settings.density_start;
        params.max_distance = _settings.max_distance;
        params.min_density = _settings.min_density;
        params.blade_height = _settings.blade_height;
        params.blade_width = _settings.blade_width;
        params.clump_size = _settings.clump_size;
        params.clump_strength = _settings.clump_strength;
        params.wind_dir = glm::vec2(std::cos(wind_angle), std::sin(wind_angle));
        params.wind_offset = _wind_offset;
        params.wind_strength = _settings.wind_strength;
        params.gust_size = _settings.gust_size;
        params.turbulence = _settings.turbulence;
        params.wind_mode = u32(_settings.wind_mode);
        params.blade_capacity = _blade_capacity;
        params.pixel_angle = 2.0f * std::tan(camera.fov() * 0.5f) / float(std::max(screen_height, 1u));
        _params.overwrite(&params, sizeof(params));
    }

    {
        shader::GrassIndirect indirect = {};
        indirect.group_count_y = _settings.groups_per_side * _settings.groups_per_side;
        indirect.group_count_z = 1;
        indirect.high_vertex_count = strip_vertex_count(high_lod_segments);
        indirect.low_vertex_count = strip_vertex_count(low_lod_segments);
        _indirect.overwrite(&indirect, sizeof(indirect));
    }

    _params.bind(BufferUsage::Uniform, params_binding);
    _tiles.bind(BufferUsage::Storage, tiles_binding);
    _visible_tiles.bind(BufferUsage::Storage, visible_tiles_binding);
    _blades.bind(BufferUsage::Storage, blades_binding);
    _indirect.bind(BufferUsage::Storage, indirect_binding);

    _tiles_program->bind();
    glDispatchCompute(align_up_to(_tile_count, 64) / 64, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_COMMAND_BARRIER_BIT);

    _terrain->heightmap().bind(0);
    _blades_program->bind();
    _indirect.bind(BufferUsage::DispatchIndirect);
    glDispatchComputeIndirect(0);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_COMMAND_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);

    _readback[_frame % readback_latency].copy_from(_indirect);
    ++_frame;
}

void Grass::render() const {
    PROFILE_GPU("Grass draw");

    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    DISABLE_FACECULL;

    for(u32 i = 0; i != 5; ++i) {
        glDisableVertexAttribArray(i);
    }

    _params.bind(BufferUsage::Uniform, params_binding);
    _blades.bind(BufferUsage::Storage, blades_binding);
    _indirect.bind(BufferUsage::DrawIndirect);
    _draw_program->bind();

    auto draw = [&](u32 segments, u32 low_lod, size_t offset) {
        _draw_program->set_uniform(HASH("segments"), segments);
        _draw_program->set_uniform(HASH("low_lod"), low_lod);
        glDrawArraysIndirect(GL_TRIANGLE_STRIP, reinterpret_cast<const void*>(offset));
    };
    draw(high_lod_segments, 0, offsetof(shader::GrassIndirect, high_vertex_count));
    draw(low_lod_segments, 1, offsetof(shader::GrassIndirect, low_vertex_count));

    ENABLE_BACKCULL_CCW;
}

}
