#version 330 core

in vec2 uv;

out vec4 out_ao;

uniform sampler2D ssao_tex;
uniform sampler2D depth_tex;
uniform vec2 texel_size;
uniform int blur_radius;
uniform float depth_threshold;
uniform float near_plane;
uniform float far_plane;

float linearizeDepth(float depth) {
    float z = depth * 2.0 - 1.0;
    return (2.0 * near_plane * far_plane) /
        (far_plane + near_plane - z * (far_plane - near_plane));
}

void main() {
    float center_depth = linearizeDepth(texture(depth_tex, uv).r);
    float radius = max(float(blur_radius), 1.0);
    float sigma = max(radius * 0.5, 0.5);

    float total = 0.0;
    float weight_sum = 0.0;
    for (int y = -blur_radius; y <= blur_radius; ++y) {
        for (int x = -blur_radius; x <= blur_radius; ++x) {
            vec2 sample_uv = uv + vec2(float(x), float(y)) * texel_size;
            if (sample_uv.x < 0.0 || sample_uv.x > 1.0 ||
                    sample_uv.y < 0.0 || sample_uv.y > 1.0)
                continue;

            float sample_depth = linearizeDepth(texture(depth_tex, sample_uv).r);
            if (abs(sample_depth - center_depth) > depth_threshold)
                continue;

            float gaussian = exp(-float(x * x + y * y) / (2.0 * sigma * sigma));
            total += texture(ssao_tex, sample_uv).r * gaussian;
            weight_sum += gaussian;
        }
    }

    float ao = weight_sum > 0.0 ? total / weight_sum : texture(ssao_tex, uv).r;
    out_ao = vec4(ao, ao, ao, 1.0);
}
