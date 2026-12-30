vec2 sample_wind(vec2 world_pos) {
    if(params.wind_mode == 0) {
        return vec2(0.0);
    }

    const vec2 dir = params.wind_dir;

    if(params.wind_mode == 1) {
        return dir * params.wind_strength * (0.6 + 0.15 * sin(params.time * 1.7));
    }

    // 2D noise scrolled in the direction of the wind, plus a second layer for more complex motion: Ghost of Tsushima talk
    const vec2 side = vec2(-dir.y, dir.x);
    const vec2 p = vec2(dot(world_pos - params.wind_offset, dir), dot(world_pos, side)) / params.gust_size;
    const vec2 q = vec2(dot(world_pos - params.wind_offset * 1.4, dir), dot(world_pos, side)) / (params.gust_size * 0.22);

    const float front = value_noise(p * vec2(1.0, 0.45), 11u) * 0.7 + value_noise(p * vec2(2.3, 1.1), 12u) * 0.3;
    const float gust = smoothstep(0.25, 0.8, front);
    const float eddy = value_noise(q, 13u) * 2.0 - 1.0;
    const float swirl = value_noise(p * 1.7, 14u) * 2.0 - 1.0;

    const float strength = params.wind_strength * max(0.0, 0.2 + gust + eddy * 0.35 * params.turbulence);

    const float angle = (swirl * 0.8 + eddy * 0.3) * params.turbulence;
    return (dir * cos(angle) + side * sin(angle)) * strength;
}

// A blade is less affected when the wind blows along its width: Jahrmann & Wimmer 2017
vec2 wind_lean(vec2 wind, vec2 facing, float height, float random) {
    const float speed = length(wind);
    if(speed <= 0.0001) {
        return vec2(0.0);
    }

    const float directional = mix(0.45, 1.0, abs(dot(wind / speed, facing)));
    const float flexibility = clamp(height / params.blade_height, 0.4, 1.5) * mix(0.75, 1.25, random);

    return wind * directional * flexibility;
}
