#version 450

#include "grass_structs.glsl"

layout(location = 0) out vec3 out_normal;
layout(location = 1) out vec3 out_side;
layout(location = 2) out vec3 out_position;
layout(location = 3) out vec2 out_uv;
layout(location = 4) flat out vec3 out_ground_normal;
layout(location = 5) flat out float out_random;
layout(location = 6) flat out float out_color_variation;

layout(binding = 2, std140) uniform Params {
    GrassParams params;
};

layout(binding = 4, std430) readonly buffer Blades {
    GrassBlade blades[];
};

uniform uint segments;
uniform uint low_lod;

void main() {
    const GrassBlade blade = blades[low_lod != 0 ? params.blade_capacity - 1 - gl_InstanceID : gl_InstanceID];

    const float height = blade.height;
    const vec2 facing = blade.facing;
    const vec2 lean = blade.wind;

    const float t = float(gl_VertexID / 2) / float(segments);
    const float across = gl_VertexID == 2 * segments ? 0.0 : ((gl_VertexID & 1) == 0 ? -1.0 : 1.0);


    // Sine wave, with a phase depending on the hash of the blade and the position along it: Ghost of Tsushima talk
    const float phase = blade.random * 6.28318530718;
    const float flutter = sin(params.time * mix(5.0, 8.0, blade.random) + phase - t * 1.5) * 0.12 * min(length(lean), 1.0);

    // The wind must neither stretch the blade nor push its tip under the ground: Jahrmann & Wimmer 2017, section 5.2.
    const vec2 push = lean + facing * flutter;
    const vec3 tip = height * normalize(vec3(facing.x * sin(blade.tilt), cos(blade.tilt), facing.y * sin(blade.tilt))
                                        + vec3(push.x, 0.0, push.y));

    // Cubic Bezier curve: the tilt and the facing place the tip, the bend pushes the middle points up: Ghost of Tsushima talk
    const vec3 p1 = mix(tip * 0.333, vec3(0.0, height * 0.45, 0.0), blade.bend);
    const vec3 p2 = mix(tip * 0.667, tip * 0.5 + vec3(0.0, height * 0.35, 0.0), blade.bend);

    const float s = 1.0 - t;
    const vec3 center = blade.position + 3.0 * s * s * t * p1 + 3.0 * s * t * t * p2 + t * t * t * tip;
    const vec3 tangent = normalize(3.0 * s * s * p1 + 6.0 * s * t * (p2 - p1) + 3.0 * t * t * (tip - p2));


    // Step sideways, orthogonally to the facing. The normal is the cross product of this side and the derivative of the curve: Ghost of Tsushima talk
    const vec3 flat_side = vec3(-facing.y, 0.0, facing.x);
    const vec3 side = normalize(flat_side - tangent * dot(flat_side, tangent));
    const vec3 normal = cross(side, tangent);

    const vec3 to_camera = params.camera_pos - center;
    const float dist = length(to_camera);
    const vec3 view_dir = to_camera / dist;

    // Shift vertices toward the camera when the blade is seen from the edge, to thicken it: Ghost of Tsushima talk
    vec3 view_side = cross(view_dir, tangent);
    const float view_side_length = length(view_side);
    vec3 offset_dir = side;
    if(view_side_length > 0.001) {
        const vec3 blade_view_side = cross(params.camera_pos - blade.position, tip);
        view_side *= (dot(blade_view_side, flat_side) < 0.0 ? -1.0 : 1.0) / view_side_length;
        const float edge_on = smoothstep(0.6, 1.0, 1.0 - abs(dot(normal, view_dir)));
        offset_dir = normalize(mix(side, view_side, edge_on * 0.7));
    }

    // At least one pixel wide, to reduce aliasing: same goal as the width correction of Jahrmann & Wimmer 2017
    const float half_width = max(blade.width, dist * params.pixel_angle) * 0.5 * (1.0 - t * t * t);

    const vec3 position = center + offset_dir * across * half_width;

    out_normal = normal;
    out_side = side;
    out_position = position;
    out_uv = vec2(across, t);
    out_ground_normal = blade.ground_normal;
    out_random = blade.random;
    out_color_variation = blade.color_variation;

    gl_Position = params.view_proj * vec4(position, 1.0);
}
