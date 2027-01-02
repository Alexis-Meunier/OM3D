// PCG based hashes: https://www.jcgt.org/published/0009/03/02/

uvec3 pcg3d(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}

vec3 hash3(ivec2 cell, uint seed) {
    return vec3(pcg3d(uvec3(uvec2(cell), seed)) >> 8u) / 16777216.0;
}

float value_noise(vec2 p, uint seed) {
    const ivec2 cell = ivec2(floor(p));
    const vec2 f = p - vec2(cell);
    const vec2 t = f * f * (3.0 - 2.0 * f);

    const float a = hash3(cell, seed).x;
    const float b = hash3(cell + ivec2(1, 0), seed).x;
    const float c = hash3(cell + ivec2(0, 1), seed).x;
    const float d = hash3(cell + ivec2(1, 1), seed).x;
    return mix(mix(a, b, t.x), mix(c, d, t.x), t.y);
}
