#version 330 core

in vec2 uv;

out vec4 out_ao;

uniform sampler2D depth_tex;
uniform sampler2D normal_tex;
uniform mat4 projection;
uniform mat4 inv_projection;
uniform vec3 samples[64];
uniform int sample_count;
uniform float radius;
uniform float bias;

float hash12(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

vec3 reconstructViewPos(vec2 texCoord, float depth) {
    vec4 clip = vec4(texCoord * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 view = inv_projection * clip;
    return view.xyz / view.w;
}

void main() {
    float depth = texture(depth_tex, uv).r;
    if (depth >= 1.0) {
        out_ao = vec4(1.0);
        return;
    }

    // Reconstruct the view-space fragment position from the depth buffer.
    vec3 frag_pos = reconstructViewPos(uv, depth);
    vec3 normal = normalize(texture(normal_tex, uv).xyz);

    // Per-pixel random rotation around the surface normal.
    vec2 rand = vec2(hash12(gl_FragCoord.xy),
            hash12(gl_FragCoord.xy + vec2(17.0, 31.0))) * 2.0 - 1.0;
    vec3 random_vec = vec3(rand, 0.0);
    vec3 tangent = random_vec - normal * dot(random_vec, normal);
    if (dot(tangent, tangent) < 1e-6) {
        tangent = cross(normal, vec3(0.0, 1.0, 0.0));
        if (dot(tangent, tangent) < 1e-6)
            tangent = cross(normal, vec3(1.0, 0.0, 0.0));
    }
    tangent = normalize(tangent);
    vec3 bitangent = cross(normal, tangent);
    mat3 tbn = mat3(tangent, bitangent, normal);

    float occlusion = 0.0;
    int count = clamp(sample_count, 1, 64);
    for (int i = 0; i < count; ++i) {
        vec3 sample_pos = frag_pos + tbn * samples[i] * radius;

        vec4 offset = projection * vec4(sample_pos, 1.0);
        if (offset.w <= 0.0)
            continue;
        offset.xyz /= offset.w;
        vec2 sample_uv = offset.xy * 0.5 + 0.5;
        if (sample_uv.x < 0.0 || sample_uv.x > 1.0 ||
                sample_uv.y < 0.0 || sample_uv.y > 1.0)
            continue;

        float sample_depth = texture(depth_tex, sample_uv).r;
        if (sample_depth >= 1.0)
            continue;

        vec3 scene_pos = reconstructViewPos(sample_uv, sample_depth);
        float range_check = smoothstep(0.0, 1.0,
                radius / max(abs(frag_pos.z - scene_pos.z), 1e-5));
        occlusion += (scene_pos.z >= sample_pos.z + bias ? 1.0 : 0.0) * range_check;
    }

    float ao = 1.0 - occlusion / float(count);
    out_ao = vec4(clamp(ao, 0.0, 1.0), 1.0, 1.0, 1.0);
}
