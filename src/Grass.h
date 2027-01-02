#ifndef GRASS_H
#define GRASS_H

#include <Camera.h>
#include <Program.h>
#include <Terrain.h>
#include <TypedBuffer.h>
#include <shader_structs.h>

#include <array>
#include <memory>

namespace OM3D {

enum class WindMode : u32 {
    None = 0,
    Uniform = 1,
    Realistic = 2,
};

struct GrassSettings {
    u32 groups_per_side = 8;

    float blade_height = 0.65f;
    float blade_width = 0.03f;

    float clump_size = 0.9f;
    float clump_strength = 0.7f;

    float lod_distance = 18.0f;
    float density_start = 15.0f;
    float max_distance = 240.0f;
    float min_density = 0.12f;

    WindMode wind_mode = WindMode::Realistic;
    float wind_strength = 0.8f;
    float wind_speed = 7.0f;
    float wind_angle = 30.0f;
    float gust_size = 14.0f;
    float turbulence = 0.6f;
};

struct GrassStats {
    u32 total_blades = 0;
    u32 visible_tiles = 0;
    u32 high_lod_blades = 0;
    u32 low_lod_blades = 0;
};

// The overall pipeline (tiles -> compute shader -> indirect draw -> Bezier blades -> G-buffer) follows
// "Procedural Grass in 'Ghost of Tsushima'" (GDC 2021): https://www.youtube.com/watch?v=Ibe1JBF5i5Y
class Grass : NonCopyable {

    public:
        Grass(const Terrain& terrain);

        GrassSettings& settings();

        const GrassStats& stats() const;

        void update(float delta_time);

        void generate(const Camera& camera, u32 screen_height);
        void render() const;

    private:
        static constexpr u32 readback_latency = 4;

        void allocate_blades();
        void read_stats();

        GrassSettings _settings;
        GrassStats _stats;

        const Terrain* _terrain = nullptr;
        u32 _tile_count = 0;

        u32 _allocated_groups_per_side = 0;
        u32 _blade_capacity = 0;

        float _time = 0.0f;
        glm::vec2 _wind_offset = {};

        std::shared_ptr<Program> _tiles_program;
        std::shared_ptr<Program> _blades_program;
        std::shared_ptr<Program> _draw_program;

        TypedBuffer<shader::GrassParams> _params;
        TypedBuffer<shader::GrassTile> _tiles;
        TypedBuffer<u32> _visible_tiles;
        TypedBuffer<shader::GrassBlade> _blades;
        TypedBuffer<shader::GrassIndirect> _indirect;

        std::array<TypedBuffer<shader::GrassIndirect>, readback_latency> _readback;
        u32 _frame = 0;
};

}

#endif // GRASS_H
