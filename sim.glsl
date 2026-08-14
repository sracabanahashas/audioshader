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
    vec2 pixel = 1.0 / u_resolution;

    // sample center and 8 neighbors
    vec4 center = texture(u_state, uv);
    vec4 left   = texture(u_state, uv + vec2(-pixel.x, 0.0));
    vec4 right  = texture(u_state, uv + vec2( pixel.x, 0.0));
    vec4 up     = texture(u_state, uv + vec2(0.0,  pixel.y));
    vec4 down   = texture(u_state, uv + vec2(0.0, -pixel.y));
    vec4 tl     = texture(u_state, uv + vec2(-pixel.x,  pixel.y));
    vec4 tr     = texture(u_state, uv + vec2( pixel.x,  pixel.y));
    vec4 bl     = texture(u_state, uv + vec2(-pixel.x, -pixel.y));
    vec4 br     = texture(u_state, uv + vec2( pixel.x, -pixel.y));

    // discrete laplacian for A and B separately
    float lA = 0.05 * (tl.r + tr.r + bl.r + br.r) + 0.20 * (left.r + right.r + up.r + down.r) - 1.00 * center.r;

    float lB = 0.05 * (tl.g + tr.g + bl.g + br.g) + 0.20 * (left.g + right.g + up.g + down.g) - 1.00 * center.g;

    float A = center.r;
    float B = center.g;

    // gray-scott parameters
    // f andf k values determine pattern family
    // defaults to produce spots:
    float f = 0.055 + u_bass * 0.01;
    float k = 0.062 + u_highs * 0.01;

    float diff_A = 1.0;
    float diff_B = 0.5;
    float dt = 0.5;

    // gray-scott update
    float reaction = A * B * B;
    float dA = diff_A * lA - reaction + f * (1.0 - A);
    float dB = diff_B * lB + reaction - (f + k) * B;

    float newA = clamp(A + dt * dA, 0.0, 1.0);
    float newB = clamp(B + dt * dB, 0.0, 1.0);

    FragColor = vec4(newA, newB, 0.0, 1.0);
}