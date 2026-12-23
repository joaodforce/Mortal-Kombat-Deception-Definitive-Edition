#version 450
// All of the port's shaders. tools/shaders.py builds each one by name and writes them, for Metal, Vulkan and Direct3D 12,
// to src/shaders/built.h. Sets are SDL's: 0 and 1 a vertex shader's textures and numbers, 2 and 3 a fragment shader's.

#if defined(skin_vertex) || defined(outline_vertex)
layout(set = 1, binding = 0) uniform Frame { mat4 vp, world; vec4 dir[2], light[2]; vec4 half_right, half_up, ambient, point_at[2], point_color[2], eye; } f;
// SDL has four blocks of 4096 bytes for each shader, so the bones come without their last row (0 0 0 1) and in two blocks
layout(set = 1, binding = 2) uniform Bones { vec4 row[240]; } bones;
layout(set = 1, binding = 3) uniform MoreBones { vec4 row[240]; } more_bones;
mat4 bone(uint i) {
    uint at = (i < 80 ? i : i - 80) * 3;
    return transpose(i < 80 ? mat4(bones.row[at], bones.row[at + 1], bones.row[at + 2], vec4(0, 0, 0, 1))
                            : mat4(more_bones.row[at], more_bones.row[at + 1], more_bones.row[at + 2], vec4(0, 0, 0, 1)));
}
layout(location = 0) in vec3 v_pos;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec2 v_uv;
layout(location = 3) in vec4 v_color;
layout(location = 4) in uvec4 v_bone;
layout(location = 5) in vec3 v_weight;
#endif

#if defined(scenery_vertex) || defined(scenery_fragment) || defined(solid_fragment)
#ifdef scenery_vertex
layout(set = 1, binding = 0)
#else
layout(set = 3, binding = 0)
#endif
uniform SceneryFrame { mat4 vp, world; vec4 color, ambient, slide, fog, fog_range, point_at[2], point_color[2], lamp_dir, lamp_color, half_right, half_up, shine, opening, seen_from, second, lamp2_dir, lamp2_color; } f;
#endif

#if defined(skin_vertex) || defined(scenery_vertex)
// the glow of hits and projectiles, weaker with distance
vec3 glow(vec3 p, vec3 n) {
    vec3 sum = vec3(0);
    for (int i = 0; i < 2; i++) {
        vec4 at = f.point_at[i];
        if (at.w < 0) sum += max(0.0, dot(n, at.xyz)) * f.point_color[i].rgb;      // the same all over
        else if (at.w > 0) {
            vec3 to = at.xyz - p; float d = length(to);
            sum += max(0.0, dot(n, to) / max(d, 1e-4)) * max(0.0, 1.0 - d / at.w) * f.point_color[i].rgb;
        }
    }
    return sum;
}
#endif

#if defined(skin_vertex) || defined(skin_fragment) || defined(clear_fragment)
#ifdef skin_vertex
layout(set = 1, binding = 1)
#else
layout(set = 3, binding = 0)
#endif
uniform Surface { vec4 color, ambient, shine, mirrors; } s;
#endif

#ifdef skin_vertex
layout(location = 0) out vec2 uv;
layout(location = 1) out vec3 lighting;
layout(location = 2) out vec2 spot;
layout(location = 3) out float facing;
void main() {
    mat4 m = bone(v_bone.x) * v_weight.x + bone(v_bone.y) * v_weight.y + bone(v_bone.z) * v_weight.z;
    vec4 p = f.world * (m * vec4(v_pos, 1));
    vec3 n = normalize((f.world * vec4((m * vec4(v_normal, 0)).xyz, 0)).xyz);
    vec3 lit = s.ambient.rgb * f.ambient.rgb;
    for (int i = 0; i < 2; i++) lit += max(0.0, -dot(n, f.dir[i].xyz)) * f.light[i].rgb;
    lit += glow(p.xyz, n);
    gl_Position = f.vp * p; gl_Position.z += s.mirrors.w * gl_Position.w;
    uv = v_uv; lighting = min(lit * s.mirrors.z, vec3(1)) * s.color.rgb;
    spot = vec2(dot(n, f.half_right.xyz), dot(n, f.half_up.xyz)); facing = dot(n, f.eye.xyz - p.xyz);
}
#endif

#if defined(skin_fragment) || defined(clear_fragment)
layout(set = 2, binding = 0) uniform sampler2D base;
layout(set = 2, binding = 1) uniform sampler2D mirror;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec3 lighting;
layout(location = 2) in vec2 spot;
layout(location = 3) in float facing;
layout(location = 0) out vec4 result;
// a round spot, or a picture spread over all directions. The picture is always laid out as if 128 wide; the weapons' is
// 32, so most directions get its dark edge.
vec3 highlight(vec2 at) {
    if (s.mirrors.x > 0) return texture(mirror, (64.0 + 63.0 * at) / vec2(textureSize(mirror, 0))).rgb;
    return vec3(pow(max(0.0, 1.0 - dot(at, at)), 0.5 * (2.0 + s.shine.w)));
}
#endif
#ifdef skin_fragment
void main() {
    vec4 t = texture(base, uv);
    vec3 bright = highlight(spot);
    if (s.mirrors.y > 0) result = vec4(mix(t.rgb * lighting, bright, s.shine.x), 1);
    else result = vec4(t.rgb * lighting + min(s.shine.rgb * bright, vec3(1)) * t.a, 1);
}
#endif
#ifdef clear_fragment
void main() {
    if (s.mirrors.z != 0 && (facing > 0) != (s.mirrors.z > 0)) discard;
    vec4 t = texture(base, uv);
    vec3 bright = highlight(spot);
    if (t.a * s.color.a <= 0.0) discard;
    result = vec4(t.rgb * lighting + min(s.shine.rgb * bright, vec3(1)) * t.a, t.a * s.color.a);
}
#endif

// ---- scenery: colours baked into the vertices, plus the arena's ambient light ----

#ifdef scenery_vertex
layout(location = 0) in vec3 v_pos;
layout(location = 1) in vec2 v_uv;
layout(location = 2) in vec2 v_uv2;
layout(location = 3) in vec4 v_color;
layout(location = 4) in vec3 v_normal;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec2 uv2;
layout(location = 2) out vec4 color;
layout(location = 3) out float clear;
layout(location = 4) out vec2 spot;
layout(location = 5) out vec3 at;
void main() {
    vec4 p = f.world * vec4(v_pos, 1);
    gl_Position = f.vp * p; at = p.xyz; uv = v_uv + f.slide.xy; uv2 = v_uv2 + f.slide.zw;
    vec4 baked = v_color * (255.0 / 128.0);     // 128 is full strength, and the console stops there however much light is added
    vec3 n = (f.world * vec4(v_normal, 0)).xyz; if (dot(n, n) > 0) n = normalize(n);
    spot = vec2(dot(n, f.half_right.xyz), dot(n, f.half_up.xyz));
    vec3 lit = glow(p.xyz, n) + max(0.0, -dot(n, f.lamp_dir.xyz)) * f.lamp_color.rgb + max(0.0, -dot(n, f.lamp2_dir.xyz)) * f.lamp2_color.rgb;
    color = vec4(min(baked.rgb * f.ambient.a + f.ambient.rgb + lit, vec3(1)), min(baked.a * f.ambient.a, 1.0)) * f.color;
    // distance fog; fighters, blood and pools do not get it, as on the PS2
    clear = f.fog.w > 0 ? (f.fog_range.y - gl_Position.w) * f.fog_range.x : 1.0;
}
#endif
// solid_fragment is for parts that hide everything behind them. It never gives up a dot, so the graphics chip can skip
// what will be covered; Apple's do that before any colour is worked out. Single dots on edges round differently.
#if defined(scenery_fragment) || defined(solid_fragment)
layout(set = 2, binding = 0) uniform sampler2D base;
layout(set = 2, binding = 1) uniform sampler2D shadow;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec2 uv2;
layout(location = 2) in vec4 color;
layout(location = 3) in float clear;
layout(location = 4) in vec2 spot;
layout(location = 5) in vec3 at;
layout(location = 0) out vec4 result;
void main() {
    vec4 t = texture(base, uv), over = texture(shadow, uv2), c = t * color;
#ifdef scenery_fragment
    if (c.a <= f.second.y) discard;
    if (f.opening.w > 0 && at.z < f.opening.z) {
        float x = mix(f.seen_from.x, at.x, (f.opening.z - f.seen_from.z) / (at.z - f.seen_from.z));
        if (x < f.opening.x || x > f.opening.y) discard;
    }
#endif
    if (f.shine.w > 0) c.rgb += f.shine.rgb * (t.a * pow(max(0.0, 1.0 - dot(spot, spot)), 0.5 * (2.0 + f.shine.w)));
    c.rgb = f.second.x > 0 ? mix(c.rgb, over.rgb * color.rgb, over.a) : c.rgb * over.a;
    result = vec4(mix(f.fog.rgb, c.rgb, clamp(clear, 0.0, 1.0)), c.a);
}
#endif

// ---- the fighters' shadows ----

#ifdef outline_vertex       // the fighter's outline as the lamp sees it
void main() {
    mat4 m = bone(v_bone.x) * v_weight.x + bone(v_bone.y) * v_weight.y + bone(v_bone.z) * v_weight.z;
    gl_Position = f.vp * (f.world * (m * vec4(v_pos, 1)));
}
#endif
#ifdef outline_fragment
layout(location = 0) out vec4 result;
void main() { result = vec4(1); }
#endif
#ifdef floor_vertex         // and laid on the floor
layout(set = 1, binding = 0) uniform Floor { mat4 vp; vec4 corner[4]; } f;
layout(location = 0) out vec2 uv;
void main() { gl_Position = f.vp * vec4(f.corner[gl_VertexIndex].xyz, 1); uv = vec2(gl_VertexIndex & 1, 1 - (gl_VertexIndex >> 1)); }
#endif
#if defined(floor_fragment) || defined(marks_fragment) || defined(finish_fragment) || defined(soft_fragment)
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
#endif
#if defined(floor_fragment) || defined(finish_fragment)
layout(set = 3, binding = 0) uniform Level { vec4 level; };
#endif
#ifdef floor_fragment
void main() { result = vec4(0, 0, 0, level.x * texture(picture, uv).r); }
#endif
#ifdef marks_fragment       // shadows drawn beforehand as the camera sees them
void main() { result = vec4(0, 0, 0, texelFetch(picture, ivec2(gl_FragCoord.xy), 0).r); }
#endif
#ifdef soft_vertex          // a triangle over the whole picture
layout(location = 0) out vec2 uv;
void main() { vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2); gl_Position = vec4(p * 2 - 1, 0, 1); uv = vec2(p.x, 1 - p.y); }
#endif
#ifdef soft_fragment        // softened once, small, so that it costs the same at any window size
void main() {
    float sum = 0, all = 0;
    for (int y = -3; y <= 3; y++) for (int x = -3; x <= 3; x++) {
        float w = exp(-0.25 * float(x * x + y * y)); all += w;
        sum += w * textureLod(picture, uv + vec2(x, y) / 256.0, 0).r;
    }
    result = vec4(sum / all);
}
#endif
#ifdef finish_fragment      // the finished picture for a screen with 8 bits: rounding falls differently on neighbouring dots
void main() {
    float dots = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) - 0.5;
    result = vec4(texture(picture, uv).rgb * level.x + level.y + dots / 255.0, 1);
}
#endif

// ---- flat pictures: position, picture and colour, multiplied ----

#ifdef sprite_vertex
layout(set = 1, binding = 0) uniform View { mat4 vp; };
layout(location = 0) in vec3 v_pos;
layout(location = 1) in vec2 v_uv;
layout(location = 2) in vec4 v_color;
layout(location = 3) in vec4 v_box;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 color;
layout(location = 2) flat out vec4 box;
void main() { gl_Position = vp * vec4(v_pos, 1); uv = v_uv; color = v_color; box = v_box; }
#endif
#ifdef sprite_fragment
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 color;
layout(location = 2) flat in vec4 box;
layout(location = 0) out vec4 result;
void main() { result = texture(picture, clamp(uv, box.xy, box.zw)) * color; }
#endif
