#version 330 core
out vec4 FragColor;
uniform vec2 u_resolution;
uniform float u_time;
uniform float u_bass;
uniform float u_mids;
uniform float u_highs;
uniform float u_overall;

void main() {
    vec2 uv = (gl_FragCoord.xy / u_resolution) * 2.0 - 1.0;
    uv.x *= u_resolution.x / u_resolution.y; // correct for aspect ratio

    // lissajous parameters driven by audio
    float freq_x = 4.0 + u_bass * 4.0;
    float freq_y = 4.0 + u_highs * 3.0;
    float phase = u_time * 2.5 + u_mids * 3.14159;

    // parametric curve: sample many points along t and measure
    // distance from current pixel to the curve
    float t = 0.0;
    float min_dist = 1.0;
    for (int i = 0; i < 256; i++) {
        t = float(i) / 256.0 * 6.28318;
        vec2 p = vec2(sin(freq_x * t + phase), sin(freq_y * t));
        p *= 0.8; // scale to fit screen
        float d = length(uv - p);
        min_dist = min(min_dist, d);
    }

    // draw curve as a thin glowing line
    float line = 0.02 / min_dist;
    vec3 color = vec3(line * u_bass, line * u_mids, line * u_highs);

    FragColor = vec4(color, 1.0);
}