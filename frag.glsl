#version 330 core
out vec4 FragColor;
uniform vec2 u_resolution;
uniform float u_time;

void main() {
    vec2 uv = gl_FragCoord.xy / u_resolution;

    vec3 color = vec3(uv.x, uv.y, abs(sin(u_time)));
    FragColor = vec4(color, 1.0);
}