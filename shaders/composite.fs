#version 330 core

in vec2 uv;

out vec4 out_col;

uniform sampler2D scene_tex;
uniform sampler2D ssao_tex;
uniform float ssao_enabled;
uniform float show_ssao;
uniform float ssao_strength;

void main() {
    if (show_ssao > 0.5) {
        float ao = texture(ssao_tex, uv).r;
        out_col = vec4(vec3(ao), 1.0);
        return;
    }

    vec3 color = texture(scene_tex, uv).rgb;
    if (ssao_enabled > 0.5) {
        float ao = texture(ssao_tex, uv).r;
        color *= mix(1.0, ao, ssao_strength);
    }

    out_col = vec4(color, 1.0);
}
