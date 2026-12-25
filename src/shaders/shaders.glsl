#version 450
// All of the port's shaders. tools/shaders.py builds each one by name and writes them, for Metal, Vulkan and Direct3D 12,
// to src/shaders/built.h. Sets are SDL's: 0 and 1 a vertex shader's textures and numbers, 2 and 3 a fragment shader's.

// With HDR on, the picture's alpha holds how much light of its own is at each dot, a sixteenth of it, so that strong lights and
// several layers have room. The colours themselves stay as they are without HDR. What is added to the picture is light, and so is what goes
// beyond white on a solid thing; anything else covers it.
#if defined(skin_glow_fragment)
#define skin_fragment
#elif defined(clear_glow_fragment)
#define clear_fragment
#elif defined(scenery_glow_fragment)
#define scenery_fragment
#elif defined(sprite_glow_fragment) || defined(sprite_full_glow_fragment)
#define sprite_fragment
#elif defined(skin_over_fragment)
#define skin_fragment
#elif defined(solid_over_fragment)
#define solid_fragment
#endif
const float UNIT = 1.0 / 16.0;
float peak(vec3 c) { return max(c.r, max(c.g, c.b)); }
vec4 light_added(vec4 c, float much, float gain) { vec3 l = clamp(c.rgb, 0.0, 1.0) * clamp(much, 0.0, 1.0); return vec4(l, peak(l) * gain * UNIT); }
vec4 light_over(vec4 c, float glare) { float p = peak(c.rgb); return vec4(c.rgb, (max(p - 1.0, 0.0) + glare * min(p, 1.0)) * UNIT); }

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
uniform Surface { vec4 color, ambient, shine, mirrors, eyes, gaze, glare, slide, around; } s;       // glare: added light's strength, its colour's, how the eyes are painted, see give_eyes in assets.c; how high the head begins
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
    // hair may win over the back it hangs down, but beside the face that much would bring its far side through the cheeks
    gl_Position = f.vp * p; gl_Position.z += s.mirrors.w * mix(1.0, 0.15, smoothstep(s.glare.w - 0.06, s.glare.w + 0.02, v_pos.y)) * gl_Position.w;
    uv = v_uv + s.slide.xy; lighting = min(lit * s.mirrors.z, vec3(1)) * s.color.rgb;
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
    if (s.mirrors.y > 1) result = vec4(t.rgb * lighting + s.shine.rgb * bright, 1);
    else if (s.mirrors.y > 0) result = vec4(mix(t.rgb * lighting, bright, s.shine.x), 1);
    else if (s.glare.y > 0) result = vec4(min(t.rgb * lighting, vec3(1)) * t.a, 1);      // weapon trails: added by as much as the picture's alpha says
    else result = vec4(t.rgb * lighting + min(s.shine.rgb * bright, vec3(1)) * t.a, 1);
#ifdef skin_glow_fragment
    result = light_added(vec4(result.rgb, 1), 1.0, s.glare.x);
#elif defined(skin_over_fragment)
    result = light_over(result, 0.0);
    vec2 at = fract(uv);
    if (s.around.z > 0 && s.mirrors.y == 0) {       // skin beside glowing eyes
        vec2 off = (at - (s.around.xy + s.around.zw) * 0.5) / (s.around.zw - s.around.xy) * 2.0;
        off.x = (abs(off.x) - 0.6) / 0.4;
        result.rgb = min(result.rgb + t.rgb * s.gaze.rgb * 0.7 * (1.0 - smoothstep(0.0, 1.0, length(off))), vec3(1));
    }
    if (s.gaze.w > 0 && s.mirrors.y == 0 && all(greaterThan(at, s.eyes.xy)) && all(lessThan(at, s.eyes.zw))) {
        vec2 off = (at - (s.eyes.xy + s.eyes.zw) * 0.5) / (s.eyes.zw - s.eyes.xy) * 2.0;
        float much, high = peak(t.rgb), low = min(t.r, min(t.g, t.b));
        if (s.glare.z == 1) much = smoothstep(0.15, 0.4, t.r - max(t.g, t.b));                                  // what is red
        else if (s.glare.z >= 3) {                                                                              // on the painted eye, or on both
            if (s.glare.z == 4) off.x = (abs(off.x) - 0.6) / 0.4;
            much = 1.0 - smoothstep(0.0, 0.9, length(off)); high = 1.0;
        } else {
            much = smoothstep(0.1, 0.35, high) * (1.0 - smoothstep(0.45, 0.6, high - low));
            if (s.glare.z == 0 && dot(off, off) > 1.0) much = 0;       // a ball is painted in a circle; what is next to it belongs to other parts
        }
        result = mix(result, vec4(s.gaze.rgb * (0.6 + 0.4 * high), s.gaze.w * UNIT), much * 0.8);
    }
#endif
}
#endif
#ifdef clear_fragment
void main() {
    if (s.mirrors.z != 0 && (facing > 0) != (s.mirrors.z > 0)) discard;
    vec4 t = texture(base, uv);
    vec3 bright = highlight(spot);
    if (t.a * s.color.a <= 0.0) discard;
    result = vec4(t.rgb * lighting + min(s.shine.rgb * bright, vec3(1)) * t.a, t.a * s.color.a);
#ifdef clear_glow_fragment
    result = light_added(result, result.a, 1.0);
#endif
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
    c.rgb = f.second.x > 1 ? c.rgb + over.rgb * color.rgb * over.a : f.second.x > 0 ? mix(c.rgb, over.rgb * color.rgb, over.a) : c.rgb * over.a;
    result = vec4(mix(f.fog.rgb, c.rgb, clamp(clear, 0.0, 1.0)), c.a);
#ifdef scenery_glow_fragment
    result = light_added(result, f.second.z > 0 ? 1.0 : result.a, 1.0 + f.second.w);
#elif defined(solid_over_fragment)
    result = light_over(result, f.second.w);
#endif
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
#if defined(floor_vertex) || defined(marks_vertex)      // and laid on the floor
layout(set = 1, binding = 0) uniform Floor { mat4 vp; vec4 corner[4]; } f;
#endif
#ifdef marks_vertex         // Direct3D refuses a pair where the first gives something that the second never reads, so marks_fragment has its own
void main() { gl_Position = f.vp * vec4(f.corner[gl_VertexIndex].xyz, 1); }
#endif
#ifdef floor_vertex
layout(location = 0) out vec2 uv;
void main() { gl_Position = f.vp * vec4(f.corner[gl_VertexIndex].xyz, 1); uv = vec2(gl_VertexIndex & 1, 1 - (gl_VertexIndex >> 1)); }
#endif
#if defined(floor_fragment) || defined(marks_fragment) || defined(finish_fragment) || defined(bright_fragment) || defined(spread_fragment) || defined(around_fragment) || defined(soft_fragment)
layout(set = 2, binding = 0) uniform sampler2D picture;
#ifndef marks_fragment
layout(location = 0) in vec2 uv;
#endif
layout(location = 0) out vec4 result;
#endif
#if defined(floor_fragment) || defined(finish_fragment) || defined(bright_fragment) || defined(spread_fragment)
layout(set = 3, binding = 0) uniform Level { vec4 level, room, square, tube; };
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
#ifdef touch_vertex         // the signs to touch: place on the screen and in their picture, both 0 to 1, left, top, width, height
layout(set = 1, binding = 0) uniform Signs { vec4 place[24], part[24], strength[24]; };
layout(location = 0) out vec3 uv;
void main() {
    int i = gl_VertexIndex / 6, k = gl_VertexIndex % 6;
    vec2 p = vec2(k == 1 || k == 2 || k == 4 ? 1.0 : 0.0, k == 2 || k == 4 || k == 5 ? 1.0 : 0.0);
    vec2 at = place[i].xy + p * place[i].zw;
    gl_Position = vec4(at.x * 2.0 - 1.0, 1.0 - at.y * 2.0, 0, 1); uv = vec3(part[i].xy + p * part[i].zw, strength[i].x);
}
#endif
#ifdef touch_fragment
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(location = 0) in vec3 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(picture, uv.xy) * uv.z; }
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
#if defined(finish_fragment) || defined(bright_fragment) || defined(spread_fragment)
// level: how much the PS2 made the picture flatter and lighter, what its 5 bits per colour lost, and how much light a tube spreads, 0 for none
vec3 shades(vec3 c) { return clamp(max(c - level.z, 0.0) * level.x + level.y, 0.0, 1.0); }
vec3 plain(vec3 v) { return tube.z > 0 ? pow(v, vec3(tube.z)) : mix(v / 12.92, pow((v + 0.055) / 1.055, vec3(2.4)), step(0.04045, v)); }      // the light a screen gives
// a television with a tube was set to be vivid. tube: how much more light it gives in the middle shades and how much stronger colours are, black and white stay;
// how a screen without HDR darkens its own shades; how much of all this
vec3 amount(vec3 v) {
    vec3 as_is = plain(v);
    if (tube.w <= 0) return as_is;
    vec3 light = pow(clamp(mix(vec3(dot(v, vec3(0.299, 0.587, 0.114))), v, tube.y), 0.0, 1.0), vec3(2.4));
    return mix(as_is, light * tube.x / (1.0 + (tube.x - 1.0) * peak(light)), tube.w);
}
float brighter(vec4 c) {        // room: how strong, the brightest the screen can do, its white, and for tests an ordinary picture
    float most = peak(c.rgb), above = room.y - 1.0;
    return room.x > 0 && above > 0 ? 1.0 + above * (1.0 - exp(-room.x * c.a / UNIT * most * most / above)) : 1.0;
}
#endif
#ifdef spread_fragment      // the light of bright places, a quarter as large, for what a tube spreads
void main() {
    vec2 dot_size = 1.0 / vec2(textureSize(picture, 0));
    vec3 sum = vec3(0);
    for (int i = 0; i < 4; i++) { vec4 c = texture(picture, uv + (vec2(i & 1, i >> 1) * 2.0 - 1.0) * dot_size); vec3 v = shades(c.rgb); sum += amount(v) * brighter(c) * smoothstep(0.5, 0.9, peak(v)); }
    result = vec4(sum * 0.25, 1);
}
#endif
#ifdef around_fragment       // the glow around bright places, from ever smaller copies of that
vec3 around(float rows) {       // the light around a dot, where the picture would have so many rows
    vec2 size = vec2(textureSize(picture, 0)), apart = vec2(rows * size.x / size.y, rows);
    float smaller = max(0.0, log2(size.y / rows));
    vec3 sum = vec3(0);
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) sum += textureLod(picture, uv + vec2(x, y) / apart, smaller).rgb * float((2 - abs(x)) * (2 - abs(y)));
    return sum / 16.0;
}
// only what is brighter than the wider surroundings, or a bright arena would turn pale
void main() { result = vec4(max(0.5 * around(100.0) + 0.5 * around(34.0) - 1.5 * around(9.0), 0.0), 1); }
#endif
#if defined(finish_fragment) || defined(bright_fragment)
layout(set = 2, binding = 1) uniform sampler2D glow;
vec3 on_a_tube(vec3 light) { return level.w > 0 ? light + level.w * texture(glow, uv).rgb * max(1.0 - light, 0.0) : light; }
#endif
#ifdef finish_fragment      // the finished picture for a screen with 8 bits: rounding falls differently on neighbouring dots
void main() {
    float dots = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) - 0.5;
    vec3 v = shades(texture(picture, uv).rgb);
    if (tube.w > 0) v = pow(min(on_a_tube(amount(v)), 1.0), vec3(1.0 / tube.z));
    result = vec4(v + dots / 255.0, 1);
}
#endif
#ifdef bright_fragment      // for a screen with room above white, which wants amounts of light. What has no light of its own is as without HDR.
void main() {
    vec4 c = texture(picture, uv);
    vec3 light = on_a_tube(amount(shades(c.rgb)) * brighter(c));
    vec2 from_middle = abs(gl_FragCoord.xy - square.xy) / square.z;     // the setup's: 1 at the edge of the brightest white
    if (square.w > 0 && max(from_middle.x, from_middle.y) < 1.0) light = vec3(max(from_middle.x, from_middle.y) < 0.5 ? square.w : 50.0);
    result = vec4(room.w > 0 ? pow(light / room.y, vec3(1.0 / 2.2)) : light * room.z, 1);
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
void main() {
    result = texture(picture, clamp(uv, box.xy, box.zw)) * color;
#ifdef sprite_glow_fragment
    result = light_added(result, result.a, 1.0);
#elif defined(sprite_full_glow_fragment)
    result = light_added(result, 1.0, 1.0);
#endif
}
#endif

// ---- pictures twice as fine ----

#if defined(enlarge_fragment) || defined(crisp_fragment)
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
#endif
#ifdef enlarge_fragment     // follows edges instead of making steps of them: after EASU from AMD's FidelityFX Super Resolution 1 (MIT, see NOTICE.md)
vec4 dot_at(vec2 p) { return textureLod(picture, (p + 0.5) / vec2(textureSize(picture, 0)), 0); }
float light(vec4 c) { return c.g + 0.5 * (c.r + c.b); }
void lean(inout vec2 dir, inout float len, float w, float up, float left, float here, float right, float down) {
    float x = right - left, y = down - up;
    float lx = clamp(abs(x) / max(max(abs(right - here), abs(here - left)), 1e-5), 0.0, 1.0);
    float ly = clamp(abs(y) / max(max(abs(down - here), abs(here - up)), 1e-5), 0.0, 1.0);
    dir += vec2(x, y) * w; len += (lx * lx + ly * ly) * w;
}
void main() {
    vec2 at = uv * vec2(textureSize(picture, 0)) - 0.5, p = floor(at), f = at - p;
    vec4 c[16];
    for (int i = 0; i < 16; i++) c[i] = dot_at(p + vec2(i & 3, i >> 2) - 1.0);
    float l[16];
    for (int i = 0; i < 16; i++) l[i] = light(c[i]);
    vec2 dir = vec2(0); float len = 0;
    lean(dir, len, (1.0 - f.x) * (1.0 - f.y), l[1], l[4], l[5], l[6], l[9]);
    lean(dir, len, f.x * (1.0 - f.y), l[2], l[5], l[6], l[7], l[10]);
    lean(dir, len, (1.0 - f.x) * f.y, l[5], l[8], l[9], l[10], l[13]);
    lean(dir, len, f.x * f.y, l[6], l[9], l[10], l[11], l[14]);
    float much = dot(dir, dir);
    dir = much < 1.0 / 32768.0 ? vec2(1, 0) : dir / sqrt(much);
    len *= 0.5; len *= len;
    float stretch = 1.0 / max(abs(dir.x), abs(dir.y));
    vec2 size = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lobe = 0.5 + (0.21 - 0.5) * len, most = 1.0 / lobe, all = 0;
    vec4 sum = vec4(0);
    for (int i = 0; i < 16; i++) {
        if (i == 0 || i == 3 || i == 12 || i == 15) continue;
        vec2 o = vec2(i & 3, i >> 2) - 1.0 - f;
        vec2 v = vec2(dot(o, dir), dot(o, vec2(-dir.y, dir.x))) * size;
        float d = min(dot(v, v), most), b = 0.4 * d - 1.0, a = lobe * d - 1.0;
        float w = (1.5625 * b * b - 0.5625) * a * a;
        sum += c[i] * w; all += w;
    }
    // nothing beyond the four dots around: no halos, and no colour that was not there
    result = clamp(sum / all, min(min(c[5], c[6]), min(c[9], c[10])), max(max(c[5], c[6]), max(c[9], c[10])));
}
#endif
#ifdef crisp_fragment       // a little sharper, within what the neighbours allow: after RCAS, from the same
void main() {
    vec2 one = 1.0 / vec2(textureSize(picture, 0));
    vec4 e = textureLod(picture, uv, 0);
    vec3 b = textureLod(picture, uv - vec2(0, one.y), 0).rgb, d = textureLod(picture, uv - vec2(one.x, 0), 0).rgb;
    vec3 f = textureLod(picture, uv + vec2(one.x, 0), 0).rgb, h = textureLod(picture, uv + vec2(0, one.y), 0).rgb;
    vec3 low = min(min(b, d), min(f, h)), high = max(max(b, d), max(f, h));
    vec3 room = max(-low / max(4.0 * high, vec3(1e-4)), (1.0 - high) / min(4.0 * low - 4.0, vec3(-1e-4)));
    float k = max(-0.1875, min(max(room.r, max(room.g, room.b)), 0.0)) * 0.8;
    result = vec4(clamp((k * (b + d + f + h) + e.rgb) / (4.0 * k + 1.0), 0.0, 1.0), e.a);
}
#endif
