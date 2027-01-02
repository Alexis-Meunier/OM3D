#version 450

#include "grass_structs.glsl"

layout(location = 0) in vec3 in_normal;
layout(location = 1) in vec3 in_side;
layout(location = 2) in vec3 in_position;
layout(location = 3) in vec2 in_uv;
layout(location = 4) flat in vec3 in_ground_normal;
layout(location = 5) flat in float in_random;
layout(location = 6) flat in float in_color_variation;

layout(location = 0) out vec4 out_color;
layout(location = 1) out vec4 out_normal;
layout(location = 2) out vec4 out_emissive;

layout(binding = 2, std140) uniform Params {
    GrassParams params;
};

void main() {
    const vec3 to_camera = params.camera_pos - in_position;
    const float dist = length(to_camera);

    vec3 normal = normalize(in_normal);
    normal *= dot(normal, to_camera) < 0.0 ? -1.0 : 1.0;
    // Tilt the normal outward to make the blade look rounded: Ghost of Tsushima talk
    normal = normalize(normal + in_side * in_uv.x * 0.5);

    // Reduce the noise of distant blades by blending toward the normal of the terrain (https://cainrademan.github.io/Unity-Grass/).
    const float far = smoothstep(5.0, 60.0, dist);
    normal = normalize(mix(normal, in_ground_normal, mix(0.5, 0.75, far)));

    // Color per clump, dark base and lighter tip, and a central vein. Ghost of Tsushima talk
    const vec3 lush = vec3(0.075, 0.19, 0.025);
    const vec3 dry = vec3(0.27, 0.27, 0.06);
    vec3 color = mix(lush, dry, smoothstep(0.25, 0.85, in_color_variation));
    color *= mix(0.8, 1.2, in_random);
    color *= mix(0.2, 1.4, in_uv.y);
    color *= mix(0.85, 1.0, smoothstep(0.0, 0.25, abs(in_uv.x)));

    out_color = vec4(color, mix(0.7, 0.95, far));
    out_normal = vec4(normal * 0.5 + 0.5, 0.0);
    out_emissive = vec4(0.0);
}
