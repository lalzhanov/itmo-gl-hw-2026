#version 330 core

layout(location = 0) in vec3 norm;
layout(location = 1) in vec3 pos;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat4 trs;
uniform float morph;

out vec3 frag_norm;
out vec3 frag_pos;

void main() {
    mat4 world_model = model * trs;
    vec3 world_pos = (world_model * vec4(pos, 1.0)).xyz;

    vec3 sphere_dir = world_pos / max(length(world_pos), 1e-6);
    vec3 sphere_pos = sphere_dir * 0.5;
    vec3 morphed_pos = mix(world_pos, sphere_pos, morph);

    vec3 world_norm = normalize(mat3(transpose(inverse(world_model))) * norm);
    world_norm = normalize(mix(world_norm, sphere_dir, morph));

    frag_pos = morphed_pos;
    frag_norm = world_norm;
    gl_Position = projection * view * vec4(morphed_pos, 1.0);
}
