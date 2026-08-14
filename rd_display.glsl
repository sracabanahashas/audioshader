#version 330 core
out vec4 FragColor;
uniform sampler2D u_state;
uniform vec2 u_resolution;
uniform float u_bass;
uniform float u_mids;
uniform float u_highs;
uniform float u_overall;

void main() {
    vec2 uv = gl_FragCoord.xy / u_resolution;
    vec4 state = texture(u_state, uv);

    float A = state.r;
    float B = state.g;

    // map chemical concentrations to color
    // B drives brightness, A-B drives hue shift
    vec3 color = mix(
        vec3(0.0, 0.1, 0.3), // color where B is low
        vec3(1.0, 0.9, 0.1), // color where B is high
        B);

    // audio modulation: overall energy brightens everything
    color *= 0.8 + u_overall * 0.8;
    
    // bass adds red tint to high-B regions
    color.r += u_bass * B * 0.5;

    // highs add blue shimmer to low-B regions
    color.b += u_highs * (1.0 - B) * 0.3;

    FragColor = vec4(color, 1.0);
}