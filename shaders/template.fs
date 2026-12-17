#version 330 core

in vec3 frag_norm;
in vec3 frag_pos;

uniform mat4 view;
uniform vec3 view_pos;
uniform vec3 base_color;
uniform float ambient_strength;
uniform float specular_strength;
uniform float shininess;

uniform float dir_light_enabled;
uniform vec3 dir_light_dir; // surface -> light
uniform vec3 dir_light_color; // color * intensity

uniform float spot_light_enabled;
uniform vec3 spot_light_pos;
uniform vec3 spot_light_dir; // light -> scene
uniform vec3 spot_light_color; // color * intensity
uniform float spot_inner_cos;
uniform float spot_outer_cos;

layout(location = 0) out vec4 out_col;
layout(location = 1) out vec4 out_normal;

vec3 phong(vec3 normal, vec3 view_dir, vec3 light_dir, vec3 light_color) {
    float diffuse = max(dot(normal, light_dir), 0.0);
    vec3 reflect_dir = reflect(-light_dir, normal);
    float specular = pow(max(dot(view_dir, reflect_dir), 0.0), shininess);
    return light_color * (base_color * diffuse + vec3(specular_strength * specular));
}

void main() {
    vec3 normal = normalize(frag_norm);
    vec3 view_dir = normalize(view_pos - frag_pos);
    vec3 color = ambient_strength * base_color;

    if (dir_light_enabled > 0.5) {
        vec3 light_dir = normalize(dir_light_dir);
        color += phong(normal, view_dir, light_dir, dir_light_color);
    }

    if (spot_light_enabled > 0.5) {
        vec3 to_frag = frag_pos - spot_light_pos;
        float dist = length(to_frag);
        vec3 from_light = to_frag / max(dist, 1e-6);
        float theta = dot(from_light, normalize(spot_light_dir));
        float inner_cos = max(spot_inner_cos, spot_outer_cos);
        float edge = max(inner_cos - spot_outer_cos, 1e-4);
        float spot_factor = clamp((theta - spot_outer_cos) / edge, 0.0, 1.0);
        if (spot_factor > 0.0) {
            vec3 light_dir = -from_light;
            color += spot_factor * phong(normal, view_dir, light_dir, spot_light_color);
        }
    }

    out_col = vec4(color, 1.0);
    out_normal = vec4(normalize(mat3(view) * normal), 1.0);
}
