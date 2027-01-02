struct GrassParams {
    mat4 view_proj;

    vec4 frustum[5];

    vec3 camera_pos;
    float time;

    float terrain_size;
    float tile_size;
    uint tile_count;
    uint groups_per_side;

    float lod_distance;
    float density_start;
    float max_distance;
    float min_density;

    float blade_height;
    float blade_width;
    float clump_size;
    float clump_strength;

    vec2 wind_dir;
    vec2 wind_offset;

    float wind_strength;
    float gust_size;
    float turbulence;
    uint wind_mode;

    uint blade_capacity;
    float pixel_angle;
    float padding_0;
    float padding_1;
};

struct GrassTile {
    vec2 origin;
    float min_y;
    float max_y;
};

// 16 floats per blade, like the instance data of the Ghost of Tsushima talk
struct GrassBlade {
    vec3 position;
    float height;

    vec3 ground_normal;
    float width;

    vec2 facing;
    vec2 wind;

    float tilt;
    float bend;
    float random;
    float color_variation;
};

struct GrassIndirect {
    uint group_count_x;
    uint group_count_y;
    uint group_count_z;

    uint total_blades;

    uint high_vertex_count;
    uint high_instance_count;
    uint high_first_vertex;
    uint high_base_instance;

    uint low_vertex_count;
    uint low_instance_count;
    uint low_first_vertex;
    uint low_base_instance;
};
