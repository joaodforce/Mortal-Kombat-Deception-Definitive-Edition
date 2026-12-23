/* Draws a scene with SDL3's GPU interface (Metal here, Direct3D or Vulkan on
   Windows). The look follows the game's own skin shading: light is worked out
   at each vertex, and the highlight is a round spot looked up from the
   direction halfway between the light and the camera, masked by the gloss
   map stored in the texture's alpha. */
#include <SDL3/SDL.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_data.h"
#include "scene.h"

typedef struct VertexFrame {
    float view_projection[4][4], world[4][4];
    float light_dir[2][4], light_color[2][4];
    float half_right[4], half_up[4], ambient[4], point_at[2][4], point_color[2][4], eye[4];
    float bones[160][4][4];
} VertexFrame;

typedef struct SceneryFrame { float view_projection[4][4], world[4][4], color[4], ambient[4], slide[4], fog[4], fog_range[4], point_at[2][4], point_color[2][4], lamp_dir[4], lamp_color[4], half_right[4], half_up[4], shine[4], opening[4], seen_from[4]; float second[4], lamp2_dir[4], lamp2_color[4]; } SceneryFrame;

typedef struct Surface { float color[4], ambient[4], shine[4], mirrors[4]; } Surface;

typedef struct ModelBuffers { SDL_GPUBuffer *vertices, *indices; SDL_GPUTexture **textures, **shadows; const unsigned char** pictures; } ModelBuffers;

static SDL_Window* window;
static SDL_GPUDevice* gpu;
static SDL_GPUGraphicsPipeline* skin_pipeline;
static SDL_GPUTexture *target, *resolved, *depth;
#define FINE SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM     /* with 8 bits, a dark arena shows coloured bands; the screen gets it with the last step mixed */
static SDL_GPUSampler* sampler;
static SDL_GPUSampler* samplers[16];    /* by wrap mode */
static SDL_GPUGraphicsPipeline* glow_pipeline;
static SDL_GPUGraphicsPipeline* clear_pipelines[2][2];     /* see-through models lit like fighters: added or mixed, hiding what is behind or not */
static SDL_GPUShader *scenery_vertex, *scenery_fragment;
static int width, height;

static const char shader_source[] =
"#include <metal_stdlib>\n using namespace metal;\n"
"struct Frame { float4x4 vp, world; float4 dir[2], light[2]; float4 half_right, half_up, ambient, point_at[2], point_color[2], eye; float4x4 bones[160]; };\n"
/* the glow of hits and projectiles, weaker with distance */
"float3 glow(float3 p, float3 n, constant float4* at, constant float4* color) {\n"
"  float3 sum = 0;\n"
"  for (int i = 0; i < 2; i++) if (at[i].w < 0) sum += max(0.0, dot(n, at[i].xyz)) * color[i].rgb;\n"      /* the same all over */
"  else if (at[i].w > 0) { float3 to = at[i].xyz - p; float d = length(to);\n"
"    sum += max(0.0, dot(n, to) / max(d, 1e-4)) * max(0.0, 1.0 - d / at[i].w) * color[i].rgb; }\n"
"  return sum; }\n"
"struct Surface { float4 color, ambient, shine, mirrors; };\n"
"struct In { float3 pos [[attribute(0)]]; float3 normal [[attribute(1)]]; float2 uv [[attribute(2)]];\n"
"  float4 color [[attribute(3)]]; uint4 bone [[attribute(4)]]; float3 weight [[attribute(5)]]; };\n"
"struct Out { float4 pos [[position]]; float2 uv; float3 light; float2 spot; float facing; };\n"
"float3 highlight(float2 at, constant Surface& s, texture2d<float> mirror) {\n"      /* a round spot, or a picture spread over all directions */
"  constexpr sampler smooth(filter::linear, mip_filter::linear, address::clamp_to_edge);\n"
"  if (s.mirrors.x > 0) return mirror.sample(smooth, (64.0 + 63.0 * at) / float2(mirror.get_width(), mirror.get_height())).rgb;\n"      /* always laid out for a 128 wide picture; the weapons' is 32, so most directions get its dark edge */
"  return float3(pow(max(0.0, 1.0 - dot(at, at)), 0.5 * (2.0 + s.shine.w))); }\n"
"vertex Out skin_vertex(In v [[stage_in]], constant Frame& f [[buffer(0)]], constant Surface& s [[buffer(1)]]) {\n"
"  float4x4 m = f.bones[v.bone.x] * v.weight.x + f.bones[v.bone.y] * v.weight.y + f.bones[v.bone.z] * v.weight.z;\n"
"  float4 p = f.world * (m * float4(v.pos, 1));\n"
"  float3 n = normalize((f.world * float4((m * float4(v.normal, 0)).xyz, 0)).xyz);\n"
"  float3 lit = s.ambient.rgb * f.ambient.rgb;\n"
"  for (int i = 0; i < 2; i++) lit += max(0.0, -dot(n, f.dir[i].xyz)) * f.light[i].rgb;\n"
"  lit += glow(p.xyz, n, f.point_at, f.point_color);\n"
"  Out o; o.pos = f.vp * p; o.pos.z += s.mirrors.w * o.pos.w; o.uv = v.uv; o.light = min(lit * s.mirrors.z, 1.0) * s.color.rgb;\n"
"  o.spot = float2(dot(n, f.half_right.xyz), dot(n, f.half_up.xyz)); o.facing = dot(n, f.eye.xyz - p.xyz); return o; }\n"
"fragment float4 skin_fragment(Out in [[stage_in]], constant Surface& s [[buffer(0)]],\n"
"    texture2d<float> base [[texture(0)]], sampler smp [[sampler(0)]], texture2d<float> mirror [[texture(1)]]) {\n"
"  float4 t = base.sample(smp, in.uv);\n"
"  float3 spot = highlight(in.spot, s, mirror);\n"
"  if (s.mirrors.y > 0) return float4(mix(t.rgb * in.light, spot, s.shine.x), 1);\n"
"  return float4(t.rgb * in.light + min(s.shine.rgb * spot, 1.0) * t.a, 1); }\n"
"fragment float4 clear_fragment(Out in [[stage_in]], constant Surface& s [[buffer(0)]],\n"
"    texture2d<float> base [[texture(0)]], sampler smp [[sampler(0)]], texture2d<float> mirror [[texture(1)]]) {\n"
"  if (s.mirrors.z != 0 && (in.facing > 0) != (s.mirrors.z > 0)) discard_fragment();\n"
"  float4 t = base.sample(smp, in.uv);\n"
"  float3 spot = highlight(in.spot, s, mirror);\n"
"  if (t.a * s.color.a <= 0.0) discard_fragment();\n"
"  return float4(t.rgb * in.light + min(s.shine.rgb * spot, 1.0) * t.a, t.a * s.color.a); }\n"
/* scenery: colours baked into the vertices, plus the arena's ambient light */
"struct SceneryFrame { float4x4 vp, world; float4 color, ambient, slide, fog, fog_range, point_at[2], point_color[2], lamp_dir, lamp_color, half_right, half_up, shine, opening, seen_from, second, lamp2_dir, lamp2_color; };\n"
"struct SIn { float3 pos [[attribute(0)]]; float2 uv [[attribute(1)]]; float2 uv2 [[attribute(2)]]; float4 color [[attribute(3)]]; float3 normal [[attribute(4)]]; };\n"
"struct SOut { float4 pos [[position]]; float2 uv, uv2; float4 color; float clear; float2 spot; float3 at; };\n"
"vertex SOut scenery_vertex(SIn v [[stage_in]], constant SceneryFrame& f [[buffer(0)]]) {\n"
"  float4 p = f.world * float4(v.pos, 1);\n"
"  SOut o; o.pos = f.vp * p; o.at = p.xyz; o.uv = v.uv + f.slide.xy; o.uv2 = v.uv2 + f.slide.zw;\n"
/* a baked 128 is full strength, and the console stops there however much light is added */
"  float4 baked = v.color * (255.0 / 128.0);\n"
"  float3 n = (f.world * float4(v.normal, 0)).xyz; n = dot(n, n) > 0 ? normalize(n) : n;\n"
"  o.spot = float2(dot(n, f.half_right.xyz), dot(n, f.half_up.xyz));\n"
"  float3 lit = glow(p.xyz, n, f.point_at, f.point_color) + max(0.0, -dot(n, f.lamp_dir.xyz)) * f.lamp_color.rgb + max(0.0, -dot(n, f.lamp2_dir.xyz)) * f.lamp2_color.rgb;\n"
"  o.color = float4(min(baked.rgb * f.ambient.a + f.ambient.rgb + lit, 1.0), min(baked.a, 1.0)) * f.color;\n"
/* distance fog; fighters, blood and pools do not get it, as on the PS2 */
"  o.clear = f.fog.w > 0 ? (f.fog_range.y - o.pos.w) * f.fog_range.x : 1.0; return o; }\n"
"fragment float4 scenery_fragment(SOut in [[stage_in]], texture2d<float> base [[texture(0)]], sampler smp [[sampler(0)]],\n"
"    texture2d<float> shadow [[texture(1)]], sampler shadow_smp [[sampler(1)]], constant SceneryFrame& f [[buffer(0)]]) {\n"
"  float4 t = base.sample(smp, in.uv), c = t * in.color;\n"
"  if (c.a <= 0.0) discard_fragment();\n"
"  if (f.opening.w > 0 && in.at.z < f.opening.z) {\n"
"    float x = mix(f.seen_from.x, in.at.x, (f.opening.z - f.seen_from.z) / (in.at.z - f.seen_from.z));\n"
"    if (x < f.opening.x || x > f.opening.y) discard_fragment(); }\n"
"  if (f.shine.w > 0) c.rgb += f.shine.rgb * (t.a * pow(max(0.0, 1.0 - dot(in.spot, in.spot)), 0.5 * (2.0 + f.shine.w)));\n"
"  float4 over = shadow.sample(shadow_smp, in.uv2);\n"
"  c.rgb = f.second.x > 0 ? mix(c.rgb, over.rgb * in.color.rgb, over.a) : c.rgb * over.a;\n"
"  return float4(mix(f.fog.rgb, c.rgb, saturate(in.clear)), c.a); }\n";

static const char shadow_source[] =
"#include <metal_stdlib>\n using namespace metal;\n"
"struct Frame { float4x4 vp, world; float4 dir[2], light[2]; float4 half_right, half_up, ambient, point_at[2], point_color[2], eye; float4x4 bones[160]; };\n"
"struct In { float3 pos [[attribute(0)]]; float3 normal [[attribute(1)]]; float2 uv [[attribute(2)]];\n"
"  float4 color [[attribute(3)]]; uint4 bone [[attribute(4)]]; float3 weight [[attribute(5)]]; };\n"
/* the fighter's outline as the lamp sees it */
"vertex float4 outline_vertex(In v [[stage_in]], constant Frame& f [[buffer(0)]]) {\n"
"  float4x4 m = f.bones[v.bone.x] * v.weight.x + f.bones[v.bone.y] * v.weight.y + f.bones[v.bone.z] * v.weight.z;\n"
"  return f.vp * (f.world * (m * float4(v.pos, 1))); }\n"
"fragment float4 outline_fragment() { return float4(1); }\n"
/* and laid on the floor */
"struct Floor { float4x4 vp; float4 corner[4]; };\n"
"struct FOut { float4 pos [[position]]; float2 uv; };\n"
"vertex FOut floor_vertex(uint i [[vertex_id]], constant Floor& f [[buffer(0)]]) {\n"
"  FOut o; o.pos = f.vp * float4(f.corner[i].xyz, 1); o.uv = float2(i & 1, 1 - (i >> 1)); return o; }\n"
"fragment float4 floor_fragment(FOut in [[stage_in]], constant float4& s [[buffer(0)]],\n"
"    texture2d<float> outline [[texture(0)]], sampler smp [[sampler(0)]]) {\n"
"  return float4(0, 0, 0, s.x * outline.sample(smp, in.uv).r); }\n"
/* softened once, small, so that it costs the same at any window size */
"vertex FOut soft_vertex(uint i [[vertex_id]]) {\n"
"  FOut o; float2 p = float2((i << 1) & 2, i & 2); o.pos = float4(p * 2 - 1, 0, 1); o.uv = float2(p.x, 1 - p.y); return o; }\n"
/* the finished picture for a screen with 8 bits: rounding falls differently on neighbouring dots */
"fragment float4 finish_fragment(FOut in [[stage_in]], constant float4& level [[buffer(0)]], texture2d<float> picture [[texture(0)]], sampler smp [[sampler(0)]]) {\n"
"  float mix = fract(52.9829189 * fract(dot(floor(in.pos.xy), float2(0.06711056, 0.00583715)))) - 0.5;\n"
"  return float4(picture.sample(smp, in.uv).rgb * level.x + level.y + mix / 255.0, 1); }\n"
"fragment float4 soft_fragment(FOut in [[stage_in]], texture2d<float> outline [[texture(0)]], sampler smp [[sampler(0)]]) {\n"
"  float sum = 0, all = 0;\n"
"  for (int y = -3; y <= 3; y++) for (int x = -3; x <= 3; x++) {\n"
"    float w = exp(-0.25 * float(x * x + y * y)); all += w;\n"
"    sum += w * outline.sample(smp, in.uv + float2(x, y) / 256.0).r; }\n"
"  return float4(sum / all); }\n";

/* Flat pictures: position, picture and colour, multiplied. */
static const char sprite_source[] =
"#include <metal_stdlib>\n using namespace metal;\n"
"struct In { float3 pos [[attribute(0)]]; float2 uv [[attribute(1)]]; float4 color [[attribute(2)]]; float4 box [[attribute(3)]]; };\n"
"struct Out { float4 pos [[position]]; float2 uv; float4 color; float4 box [[flat]]; };\n"
"vertex Out sprite_vertex(In in [[stage_in]], constant float4x4& vp [[buffer(0)]]) {\n"
"  return {vp * float4(in.pos, 1), in.uv, in.color, in.box}; }\n"
"fragment float4 sprite_fragment(Out in [[stage_in]], texture2d<float> t [[texture(0)]], sampler smp [[sampler(0)]]) {\n"
"  return t.sample(smp, clamp(in.uv, in.box.xy, in.box.zw)) * in.color; }\n";

static int fail(const char* what) { fprintf(stderr, "%s: %s\n", what, SDL_GetError()); return 0; }

static SDL_GPUShader* shader_from(const char* source, size_t size, const char* entry, SDL_GPUShaderStage stage, int uniforms, int samplers) {
    SDL_GPUShaderCreateInfo info = {0};
    info.code = (const Uint8*)source;
    info.code_size = size;
    info.entrypoint = entry;
    info.format = SDL_GPU_SHADERFORMAT_MSL;
    info.stage = stage;
    info.num_uniform_buffers = uniforms;
    info.num_samplers = samplers;
    return SDL_CreateGPUShader(gpu, &info);
}

static SDL_GPUShader* shader(const char* entry, SDL_GPUShaderStage stage, int uniforms, int samplers) {
    return shader_from(shader_source, sizeof shader_source, entry, stage, uniforms, samplers);
}

/* The engine's blend codes, 1 zero to 10 inverse destination colour. */
static SDL_GPUBlendFactor blend_factor(int code) {
    static const SDL_GPUBlendFactor f[] = {SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE,
        SDL_GPU_BLENDFACTOR_SRC_COLOR, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR, SDL_GPU_BLENDFACTOR_SRC_ALPHA,
        SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_GPU_BLENDFACTOR_DST_ALPHA, SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA,
        SDL_GPU_BLENDFACTOR_DST_COLOR, SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR};
    return f[code > 0 && code < 11 ? code : 0];
}

/* One pipeline for each combination of settings the scenery uses, made when first needed. */
static SDL_GPUGraphicsPipeline* scenery_pipeline(const SceneModel* m) {
    static struct { int key; SDL_GPUGraphicsPipeline* pipeline; } made[64];
    static int count;
    int from = m->blend_from ? m->blend_from : 5, to = m->blend_to ? m->blend_to : 6;
    int key = from | to << 4 | (m->two_sided != 0) << 8 | (m->no_depth_test != 0) << 9 | (m->no_depth_write != 0) << 10;
    SDL_GPUGraphicsPipelineCreateInfo p = {0};
    SDL_GPUColorTargetDescription color = {0};
    SDL_GPUVertexBufferDescription buffer = {0, sizeof(NativeVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    SDL_GPUVertexAttribute attributes[] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(NativeVertex, pos)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(NativeVertex, uv)},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(NativeVertex, uv2)},
        {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(NativeVertex, color)},
        {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(NativeVertex, normal)},
    };
    for (int i = 0; i < count; i++) if (made[i].key == key) return made[i].pipeline;
    if (count == 64) return made[0].pipeline;
    p.vertex_shader = scenery_vertex; p.fragment_shader = scenery_fragment;
    p.vertex_input_state.vertex_buffer_descriptions = &buffer;
    p.vertex_input_state.num_vertex_buffers = 1;
    p.vertex_input_state.vertex_attributes = attributes;
    p.vertex_input_state.num_vertex_attributes = 5;
    p.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_4;
    p.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    p.depth_stencil_state.enable_depth_test = !m->no_depth_test;
    p.depth_stencil_state.enable_depth_write = !m->no_depth_write;
    p.rasterizer_state.enable_depth_clip = true;
    p.rasterizer_state.cull_mode = m->two_sided ? SDL_GPU_CULLMODE_NONE : SDL_GPU_CULLMODE_BACK;
    p.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    color.format = FINE;
    color.blend_state.enable_blend = true;
    color.blend_state.src_color_blendfactor = blend_factor(from);
    color.blend_state.dst_color_blendfactor = blend_factor(to);
    color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    p.target_info.color_target_descriptions = &color;
    p.target_info.num_color_targets = 1;
    p.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    p.target_info.has_depth_stencil_target = true;
    made[count].key = key;
    made[count].pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    if (made[count].pipeline == 0) fail("scenery pipeline");
    return made[count++].pipeline;
}

/* Wrap modes sit in the texture's flags: 1 repeat, 2 mirror, 3 clamp, for each direction. */
static SDL_GPUSampler* sampler_for(int flags) {
    int u = (flags >> 8) & 3, v = (flags >> 12) & 3;
    static const SDL_GPUSamplerAddressMode mode[4] = {SDL_GPU_SAMPLERADDRESSMODE_REPEAT, SDL_GPU_SAMPLERADDRESSMODE_REPEAT,
        SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT, SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE};
    SDL_GPUSampler** s = &samplers[u | v << 2];
    if (*s == 0) {
        SDL_GPUSamplerCreateInfo info = {0};
        info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
        info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        info.max_lod = 16; info.enable_anisotropy = true; info.max_anisotropy = 8;
        info.address_mode_u = mode[u]; info.address_mode_v = mode[v];
        *s = SDL_CreateGPUSampler(gpu, &info);
    }
    return *s;
}

/* ---- the fighters' shadows ---- */

#define OUTLINE 512                 /* the original draws 256 and halves it */
#define SOFT 256
#define SHADOW_REACH 1.7f           /* how far around the fighter's middle the lamp looks */
#define SHADOW_ORDER 0xC            /* after the ground, before the rest of the scenery */
static SDL_GPUGraphicsPipeline *outline_pipeline, *soft_pipeline, *floor_pipeline;
static SDL_GPUTexture *outline_target, *outline, *shadow_maps[2];

static int start_shadows(const SDL_GPUGraphicsPipelineCreateInfo* fighter) {
    SDL_GPUGraphicsPipelineCreateInfo p = *fighter;     /* the same vertices as the fighters */
    SDL_GPUColorTargetDescription color = {0};
    SDL_GPUTextureCreateInfo t = {0};
    t.format = color.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    t.width = t.height = OUTLINE; t.layer_count_or_depth = 1; t.num_levels = 1;
    t.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET; t.sample_count = SDL_GPU_SAMPLECOUNT_4;
    outline_target = SDL_CreateGPUTexture(gpu, &t);
    t.usage |= SDL_GPU_TEXTUREUSAGE_SAMPLER; t.sample_count = SDL_GPU_SAMPLECOUNT_1;
    outline = SDL_CreateGPUTexture(gpu, &t);
    t.width = t.height = SOFT;
    for (int i = 0; i < 2; i++) shadow_maps[i] = SDL_CreateGPUTexture(gpu, &t);

    p.vertex_shader = shader_from(shadow_source, sizeof shadow_source, "outline_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    p.fragment_shader = shader_from(shadow_source, sizeof shadow_source, "outline_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    if (!p.vertex_shader || !p.fragment_shader) return 0;
    p.depth_stencil_state.enable_depth_test = p.depth_stencil_state.enable_depth_write = false;
    p.rasterizer_state.enable_depth_clip = false;
    p.target_info.color_target_descriptions = &color;
    p.target_info.has_depth_stencil_target = false;
    outline_pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);

    p.vertex_input_state = (SDL_GPUVertexInputState){0};
    p.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    p.vertex_shader = shader_from(shadow_source, sizeof shadow_source, "soft_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
    p.fragment_shader = shader_from(shadow_source, sizeof shadow_source, "soft_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
    if (!p.vertex_shader || !p.fragment_shader) return 0;
    soft_pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);

    p = *fighter;
    p.vertex_input_state = (SDL_GPUVertexInputState){0};
    p.vertex_shader = shader_from(shadow_source, sizeof shadow_source, "floor_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    p.fragment_shader = shader_from(shadow_source, sizeof shadow_source, "floor_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    if (!p.vertex_shader || !p.fragment_shader) return 0;
    p.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
    p.depth_stencil_state.enable_depth_write = false;
    color.format = FINE;
    color.blend_state.enable_blend = true;
    color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    p.target_info.color_target_descriptions = &color;
    floor_pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    return outline_pipeline && soft_pipeline && floor_pipeline && outline_target && outline && shadow_maps[0] && shadow_maps[1];
}

static SDL_GPUTexture* surface(SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int samples) {
    SDL_GPUTextureCreateInfo info = {0};
    info.format = format; info.usage = usage;
    info.width = width; info.height = height;
    info.layer_count_or_depth = 1; info.num_levels = 1;
    info.sample_count = samples == 4 ? SDL_GPU_SAMPLECOUNT_4 : SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture(gpu, &info);
}

int renderer_start(int w, int h, int show_window) {
    SDL_GPUGraphicsPipelineCreateInfo p = {0};
    SDL_GPUColorTargetDescription color = {0};
    SDL_GPUVertexBufferDescription buffer = {0, sizeof(NativeVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    SDL_GPUVertexAttribute attributes[] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(NativeVertex, pos)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(NativeVertex, normal)},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(NativeVertex, uv)},
        {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(NativeVertex, color)},
        {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4, offsetof(NativeVertex, bone)},
        {5, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(NativeVertex, weight)},
    };
    SDL_GPUSamplerCreateInfo s = {0};

    width = w; height = h;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return fail("video");
    gpu = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, getenv("MKD_GPU_DEBUG") != 0, 0);
    if (gpu == 0) return fail("graphics device");
    if (show_window) {
        window = SDL_CreateWindow("Mortal Kombat: Deception (native prototype)", 1280, 720,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (show_window == 2 ? SDL_WINDOW_HIDDEN : 0));
        if (window == 0 || !SDL_ClaimWindowForGPUDevice(gpu, window)) return fail("window");
    }
    target = surface(FINE, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, 4);
    resolved = surface(FINE, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, 1);
    depth = surface(SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, 4);
    if (!target || !resolved || !depth) return fail("render surfaces");

    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
    s.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    s.max_lod = 16; s.enable_anisotropy = true; s.max_anisotropy = 8;
    sampler = SDL_CreateGPUSampler(gpu, &s);

    p.vertex_shader = shader("skin_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 2, 0);
    p.fragment_shader = shader("skin_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    if (!p.vertex_shader || !p.fragment_shader) return fail("shaders");
    p.vertex_input_state.vertex_buffer_descriptions = &buffer;
    p.vertex_input_state.num_vertex_buffers = 1;
    p.vertex_input_state.vertex_attributes = attributes;
    p.vertex_input_state.num_vertex_attributes = 6;
    p.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_4;
    p.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    p.depth_stencil_state.enable_depth_test = true;
    p.depth_stencil_state.enable_depth_write = true;
    p.rasterizer_state.enable_depth_clip = true;
    color.format = FINE;
    p.target_info.color_target_descriptions = &color;
    p.target_info.num_color_targets = 1;
    p.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    p.target_info.has_depth_stencil_target = true;
    skin_pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    /* sword trails: added to what is behind them */
    p.depth_stencil_state.enable_depth_write = false;
    color.blend_state.enable_blend = true;
    color.blend_state.src_color_blendfactor = color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    glow_pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    if (glow_pipeline == 0) return fail("glow pipeline");
    {
        SDL_GPUShader* solid = p.fragment_shader;
        p.fragment_shader = shader("clear_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
        if (p.fragment_shader == 0) return fail("shaders");
        color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        for (int mixed = 0; mixed < 2; mixed++) for (int hides = 0; hides < 2; hides++) {
            color.blend_state.dst_color_blendfactor = mixed ? SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ONE;
            p.depth_stencil_state.enable_depth_write = hides;
            if ((clear_pipelines[mixed][hides] = SDL_CreateGPUGraphicsPipeline(gpu, &p)) == 0) return fail("see-through pipeline");
        }
        SDL_ReleaseGPUShader(gpu, p.fragment_shader);
        p.fragment_shader = solid;
        color.blend_state.src_color_blendfactor = color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        p.depth_stencil_state.enable_depth_write = false;
    }
    if (skin_pipeline == 0) return fail("pipeline");
    if (!start_shadows(&p)) return fail("shadows");
    SDL_ReleaseGPUShader(gpu, p.vertex_shader);
    SDL_ReleaseGPUShader(gpu, p.fragment_shader);
    scenery_vertex = shader("scenery_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    scenery_fragment = shader("scenery_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    if (!scenery_vertex || !scenery_fragment) return fail("scenery shaders");
    return 1;
}

static SDL_GPUBuffer* make_buffer(SDL_GPUBufferUsageFlags usage, const void* data, Uint32 size) {
    SDL_GPUBufferCreateInfo info = {usage, size, 0};
    SDL_GPUTransferBufferCreateInfo t = {SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
    SDL_GPUBuffer* b = SDL_CreateGPUBuffer(gpu, &info);
    SDL_GPUTransferBuffer* up = SDL_CreateGPUTransferBuffer(gpu, &t);
    SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(c);
    SDL_GPUTransferBufferLocation from = {up, 0};
    SDL_GPUBufferRegion to = {b, 0, size};
    memcpy(SDL_MapGPUTransferBuffer(gpu, up, false), data, size);
    SDL_UnmapGPUTransferBuffer(gpu, up);
    SDL_UploadToGPUBuffer(pass, &from, &to, false);
    SDL_EndGPUCopyPass(pass);
    SDL_SubmitGPUCommandBuffer(c);
    SDL_ReleaseGPUTransferBuffer(gpu, up);
    return b;
}

static SDL_GPUTexture* make_texture(const unsigned char* pixels, int w, int h) {
    static const unsigned char white[4] = {255, 255, 255, 255};
    SDL_GPUTextureCreateInfo info = {0};
    SDL_GPUTransferBufferCreateInfo t = {SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, 0, 0};
    SDL_GPUTextureTransferInfo from = {0};
    SDL_GPUTextureRegion to = {0};
    if (pixels == 0) { pixels = white; w = h = 1; }
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    info.width = w; info.height = h; info.layer_count_or_depth = 1;
    for (int m = w > h ? w : h; m; m >>= 1) info.num_levels++;
    SDL_GPUTexture* texture = SDL_CreateGPUTexture(gpu, &info);
    t.size = w * h * 4;
    from.transfer_buffer = SDL_CreateGPUTransferBuffer(gpu, &t);
    memcpy(SDL_MapGPUTransferBuffer(gpu, from.transfer_buffer, false), pixels, t.size);
    SDL_UnmapGPUTransferBuffer(gpu, from.transfer_buffer);
    to.texture = texture; to.w = w; to.h = h; to.d = 1;
    SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(c);
    SDL_UploadToGPUTexture(pass, &from, &to, false);
    SDL_EndGPUCopyPass(pass);
    if (info.num_levels > 1) SDL_GenerateMipmapsForGPUTexture(c, texture);
    SDL_SubmitGPUCommandBuffer(c);
    SDL_ReleaseGPUTransferBuffer(gpu, from.transfer_buffer);
    return texture;
}

static struct { const unsigned char* pixels; SDL_GPUTexture* texture; } *known;
static int known_count;
static ModelBuffers** sent;
static int sent_count;

/* Scenery parts share pictures, so each is sent once. */
static SDL_GPUTexture* shared_texture(const unsigned char* pixels, int w, int h) {
    for (int i = 0; i < known_count; i++) if (known[i].pixels == pixels) return known[i].texture;
    known = realloc(known, (known_count + 1) * sizeof *known);
    known[known_count].pixels = pixels;
    return known[known_count++].texture = make_texture(pixels, w, h);
}

/* A material can change its picture while the game runs, as flames do. */
static void follow_pictures(SceneModel* model) {
    ModelBuffers* b = model->mesh->gpu;
    for (int i = 0; i < model->material_count; i++) {
        SceneMaterial* m = &model->materials[i];
        if (b->pictures[i] == m->pixels) continue;
        b->pictures[i] = m->pixels;
        b->textures[i] = shared_texture(m->pixels, m->width, m->height);
    }
}

static ModelBuffers* upload(SceneModel* model) {
    ModelBuffers* b = calloc(1, sizeof *b);
    sent = realloc(sent, (sent_count + 1) * sizeof *sent);
    sent[sent_count++] = b;
    b->vertices = make_buffer(SDL_GPU_BUFFERUSAGE_VERTEX, model->mesh->vertices, (model->mesh->vertex_count + !model->mesh->vertex_count) * sizeof(NativeVertex));
    b->indices = make_buffer(SDL_GPU_BUFFERUSAGE_INDEX, model->mesh->indices, (model->mesh->index_count + !model->mesh->index_count) * 4);      /* a few models are empty */
    b->textures = calloc(model->material_count, sizeof *b->textures);
    b->shadows = calloc(model->material_count, sizeof *b->shadows);
    b->pictures = calloc(model->material_count, sizeof *b->pictures);
    for (int i = 0; i < model->material_count; i++) {
        SceneMaterial* m = &model->materials[i];
        b->pictures[i] = m->pixels;
        b->textures[i] = shared_texture(m->pixels, m->width, m->height);
        b->shadows[i] = shared_texture(m->shadow, m->shadow_width, m->shadow_height);
    }
    return b;
}

/* After a snapshot is put back: other pictures and models may stand at the same addresses, so all are sent afresh. */
void renderer_forget(void) {
    for (int i = 0; i < known_count; i++) SDL_ReleaseGPUTexture(gpu, known[i].texture);
    for (int i = 0; i < sent_count; i++) {
        SDL_ReleaseGPUBuffer(gpu, sent[i]->vertices); SDL_ReleaseGPUBuffer(gpu, sent[i]->indices);
        free(sent[i]->textures); free(sent[i]->shadows); free(sent[i]);
    }
    known_count = sent_count = 0;
}

static void unit(float v[3]) {
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 0) { v[0] /= l; v[1] /= l; v[2] /= l; }
}
static void cross(const float a[3], const float b[3], float o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}

static void bind_mesh(SDL_GPURenderPass* pass, ModelBuffers* b) {
    SDL_GPUBufferBinding vb = {b->vertices, 0}, ib = {b->indices, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
}

/* A limb that came off is drawn from its own place instead of the body's. */
static void use_limb(SDL_GPUCommandBuffer* c, VertexFrame* frame, const SceneModel* model, int limb) {
    memcpy(frame->world, limb >= 0 && (model->limbs_off >> limb & 1) ? model->limb_worlds[limb] : model->world, sizeof frame->world);
    SDL_PushGPUVertexUniformData(c, 0, frame, sizeof *frame - (160 - model->bone_count) * sizeof frame->bones[0]);
}

static SceneLights* scene;      /* the glows are the same for everyone they reach */
static void place_glows(const SceneModel* model, float at[2][4], float color[2][4]) {
    memcpy(at, scene->point_at, sizeof scene->point_at); memcpy(color, scene->point_color, sizeof scene->point_color);
    if (!model->glowed_on) at[0][3] = at[1][3] = 0;
}

/* SpecularMaterialCalcMatrix: a highlight sits halfway between lamp and camera; a camera facing the light is folded back */
static void aim_highlight(const float eye_at[4], const float from[4], float right[4], float above[4]) {
    float half[3], up[3] = {0, 1, 0}, dot = eye_at[0] * from[0] + eye_at[1] * from[1] + eye_at[2] * from[2];
    for (int i = 0; i < 3; i++) half[i] = eye_at[i] + from[i] - (dot < 0 ? 2 * dot * from[i] : 0);
    unit(half);
    cross(up, half, right); unit(right);
    cross(half, right, above);
}

/* Clothes with an inside and an outside lie in one place, and what comes last is seen. As on the console: plain pieces first,
   then the marked ones from the lowest number up; of two with the same number the later one goes first. */
static int piece_order(const SceneModel* model, unsigned char* order) {
    int n = 0, plain, count = model->mesh->sub_count < 256 ? model->mesh->sub_count : 256;
    for (int i = 0; i < count; i++) if (!model->materials[model->mesh->subs[i].material].blended) order[n++] = i;
    plain = n;
    for (int i = 0; i < count; i++) {
        const SceneMaterial* m = &model->materials[model->mesh->subs[i].material];
        int at = plain;
        if (!m->blended) continue;
        while (at < n && model->materials[model->mesh->subs[order[at]].material].order < m->order) at++;
        memmove(order + at + 1, order + at, n - at); order[at] = i; n++;
    }
    return n;
}

static int marked_turn;     /* 0: a fighter's plain pieces, 1: the marked ones, once everything solid is drawn */
static void draw_fighter(SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SceneModel* model, SceneLights* lights, const float vp[4][4]) {
    static VertexFrame frame;
    int glows = model->blend_from == 2 && model->blend_to == 2;     /* unlit, and added to the picture */
    ModelBuffers* b = model->mesh->gpu;

    memcpy(frame.view_projection, vp, sizeof frame.view_projection);
    memcpy(frame.world, model->world, sizeof frame.world);
    memcpy(frame.light_dir, lights->dir, sizeof frame.light_dir);
    memcpy(frame.light_color, lights->color, sizeof frame.light_color);
    memcpy(frame.ambient, lights->ambient, sizeof frame.ambient);
    place_glows(model, frame.point_at, frame.point_color);
    /* GCSpecSkinLighting: a glow has one strength for the whole fighter, and the arena's lamps give way to it by up to half */
    float most = 0;
    for (int i = 0; i < 2; i++) if (frame.point_at[i][3] > 0) {
        float to[3], far = 0;
        for (int k = 0; k < 3; k++) { to[k] = frame.point_at[i][k] - frame.world[3][k]; far += to[k] * to[k]; }
        far = sqrtf(far);
        float strength = fmaxf(0, 1 - far / frame.point_at[i][3]);
        for (int k = 0; k < 3; k++) { frame.point_at[i][k] = to[k] / fmaxf(far, 1e-4f); frame.point_color[i][k] *= strength; }
        frame.point_at[i][3] = -1;
        most = fmaxf(most, strength);
    }
    for (int i = 0; i < 2; i++) for (int k = 0; k < 3; k++) frame.light_color[i][k] *= fmaxf(0.5f, 1 - most);
    if (glows) { frame.point_at[0][3] = frame.point_at[1][3] = 0; memset(frame.light_color, 0, sizeof frame.light_color); for (int i = 0; i < 4; i++) frame.ambient[i] = 1; }
    memcpy(frame.bones, model->bones, model->bone_count * sizeof *model->bones);
    memcpy(frame.eye, scene->eye_from, sizeof frame.eye);
    aim_highlight(lights->eye_at, lights->shine_dir, frame.half_right, frame.half_up);
    SDL_PushGPUVertexUniformData(c, 0, &frame, sizeof frame - (160 - model->bone_count) * sizeof frame.bones[0]);

    SDL_BindGPUGraphicsPipeline(pass, glows ? glow_pipeline : model->order >= 0x12 ? clear_pipelines[model->blend_to != 2][!model->no_depth_write] : skin_pipeline);
    bind_mesh(pass, b);
    unsigned char order[256];
    int pieces = piece_order(model, order), through = 0;
    int main_axis = 0;      /* depth is a + b / distance; b comes out of the camera's matrix */
    for (int k = 1; k < 3; k++) if (fabsf(vp[k][3]) > fabsf(vp[main_axis][3])) main_axis = k;
    float per_distance = vp[3][2] - vp[main_axis][2] / vp[main_axis][3] * vp[3][3];
    /* as on the console, marked pieces go in two rounds: from the lowest number up what faces away, then from the highest down what faces the camera */
    int rounds = marked_turn ? 2 : 1;
    for (int j = 0; j < pieces * rounds; j++) {
        NativeSubMesh* sub = &model->mesh->subs[order[j < pieces ? j : 2 * pieces - 1 - j]];
        SceneMaterial* m = &model->materials[sub->material];
        Surface s;
        if (m->hidden || sub->index_count == 0) continue;
        if (model->order < 0x12 && !glows && m->blended != marked_turn) continue;
        if (glows && marked_turn) continue;
        memcpy(s.color, m->color, 16); memcpy(s.ambient, m->ambient, 16); memcpy(s.shine, m->shine, 16);
        memset(s.mirrors, 0, 16); s.mirrors[0] = m->mirror != 0; s.mirrors[1] = m->iced; s.mirrors[2] = m->boost;
        s.mirrors[3] = m->nearer * per_distance;
        for (int k = 0; k < 3; k++) s.shine[k] = glows ? 0 : m->iced ? 0.4f : s.shine[k] * lights->shine_color[k];
        if (model->limbs_off) use_limb(c, &frame, model, m->limb);
        if (glows) for (int k = 0; k < 4; k++) s.ambient[k] = 1;
        SDL_PushGPUVertexUniformData(c, 1, &s, sizeof s);
        s.mirrors[2] = !marked_turn ? 0 : j < pieces ? -1 : 1;      /* here: which side to draw */
        SDL_PushGPUFragmentUniformData(c, 0, &s, sizeof s);
        SDL_GPUTextureSamplerBinding t[2] = {{b->textures[sub->material], model->order >= 0x12 ? sampler_for(m->sampling) : sampler}, {shared_texture(m->mirror, m->mirror_width, m->mirror_height), sampler}};
        /* marked pieces come last and let what is behind them through, by their picture's alpha */
        if (m->blended && !through && !glows && model->order < 0x12) { through = 1; SDL_BindGPUGraphicsPipeline(pass, clear_pipelines[1][1]); }
        SDL_BindGPUFragmentSamplers(pass, 0, t, 2);
        SDL_DrawGPUIndexedPrimitives(pass, sub->index_count, 1, sub->first_index, 0, 0);
    }
}

/* Before the scene: the outline of one fighter from the lamp's side. */
static void draw_outline(SDL_GPUCommandBuffer* c, SceneModel* model, const SceneLights* lights, SDL_GPUTexture* to) {
    static VertexFrame frame;
    SDL_GPUColorTargetInfo color = {0};
    for (int row = 0; row < 4; row++) for (int i = 0; i < 2; i++) {
        const float* axis = lights->shadow_axes[i];
        frame.view_projection[row][i] = row < 3 ? axis[row] / SHADOW_REACH
            : -(axis[0] * model->world[3][0] + axis[1] * model->world[3][1] + axis[2] * model->world[3][2]) / SHADOW_REACH;
    }
    frame.view_projection[3][2] = 0.5f; frame.view_projection[3][3] = 1;
    memcpy(frame.world, model->world, sizeof frame.world);
    memcpy(frame.bones, model->bones, model->bone_count * sizeof *model->bones);
    color.texture = outline_target; color.resolve_texture = outline;
    color.load_op = SDL_GPU_LOADOP_CLEAR; color.store_op = SDL_GPU_STOREOP_RESOLVE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &color, 1, 0);
    SDL_BindGPUGraphicsPipeline(pass, outline_pipeline);
    SDL_PushGPUVertexUniformData(c, 0, &frame, sizeof frame);
    bind_mesh(pass, model->mesh->gpu);
    for (int i = 0; i < model->mesh->sub_count; i++) {
        NativeSubMesh* sub = &model->mesh->subs[i];
        if (model->materials[sub->material].hidden || sub->index_count == 0) continue;
        if (model->limbs_off) use_limb(c, &frame, model, model->materials[sub->material].limb);
        SDL_DrawGPUIndexedPrimitives(pass, sub->index_count, 1, sub->first_index, 0, 0);
    }
    SDL_EndGPURenderPass(pass);

    SDL_GPUTextureSamplerBinding t = {outline, sampler_for(0x3300)};
    color = (SDL_GPUColorTargetInfo){0};
    color.texture = to; color.load_op = SDL_GPU_LOADOP_DONT_CARE; color.store_op = SDL_GPU_STOREOP_STORE;
    pass = SDL_BeginGPURenderPass(c, &color, 1, 0);
    SDL_BindGPUGraphicsPipeline(pass, soft_pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

/* The lamp's square around the fighter, slid along its light onto the floor. */
static void draw_shadow(SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, const SceneModel* model, const SceneLights* lights, SDL_GPUTexture* map, const float vp[4][4]) {
    struct { float vp[4][4], corner[4][4]; } floor;
    const float (*axis)[4] = lights->shadow_axes;
    float settings[4] = {lights->shadow_strength, 0, 0, 0};
    SDL_GPUTextureSamplerBinding t = {map, sampler_for(0x3300)};
    memcpy(floor.vp, vp, sizeof floor.vp);
    for (int i = 0; i < 4; i++) {
        float p[3], down;
        for (int k = 0; k < 3; k++) p[k] = model->world[3][k] + SHADOW_REACH * ((i & 1 ? 1 : -1) * axis[0][k] + (i & 2 ? 1 : -1) * axis[1][k]);
        down = (lights->shadow_floor + 0.005f - p[1]) / axis[2][1];
        for (int k = 0; k < 3; k++) floor.corner[i][k] = p[k] + down * axis[2][k];
        floor.corner[i][3] = 1;
    }
    SDL_BindGPUGraphicsPipeline(pass, floor_pipeline);
    SDL_PushGPUVertexUniformData(c, 0, &floor, sizeof floor);
    SDL_PushGPUFragmentUniformData(c, 0, settings, sizeof settings);
    SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
}

static void draw_scenery(SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SceneModel* model, SceneLights* lights, const float vp[4][4]) {
    SceneryFrame frame;
    ModelBuffers* b = model->mesh->gpu;
    memcpy(frame.view_projection, vp, sizeof frame.view_projection);
    memcpy(frame.world, model->world, sizeof frame.world);
    memcpy(frame.fog, lights->fog, sizeof frame.fog);
    if (model->sky) frame.fog[3] = 0;
    memcpy(frame.opening, model->opening, sizeof frame.opening); memcpy(frame.seen_from, model->seen_from, sizeof frame.seen_from);
    float depth = lights->fog_to - lights->fog_from;
    frame.fog_range[0] = depth > 0 ? 1 / depth : 1; frame.fog_range[1] = lights->fog_to;
    place_glows(model, frame.point_at, frame.point_color);
    if (model->lights) {
        memcpy(frame.lamp_dir, lights->dir[0], 16); memcpy(frame.lamp_color, lights->color[0], 16); memset(frame.lamp2_color, 0, 16);
    } else {
        memcpy(frame.lamp_dir, lights->scenery_dir[0], 16); memcpy(frame.lamp_color, lights->scenery_color[0], 16);
        memcpy(frame.lamp2_dir, lights->scenery_dir[1], 16); memcpy(frame.lamp2_color, lights->scenery_color[1], 16);
    }
    aim_highlight(lights->eye_at, lights->scenery_shine_dir, frame.half_right, frame.half_up);
    SDL_BindGPUGraphicsPipeline(pass, scenery_pipeline(model));
    bind_mesh(pass, b);
    for (int i = 0; i < model->mesh->sub_count; i++) {
        NativeSubMesh* sub = &model->mesh->subs[i];
        SceneMaterial* m = &model->materials[sub->material];
        if (m->hidden || sub->index_count == 0) continue;
        memcpy(frame.color, m->color, sizeof frame.color); memcpy(frame.slide, m->slide, sizeof frame.slide);
        for (int k = 0; k < 4; k++) frame.ambient[k] = (model->lights ? lights->ambient : lights->scenery_ambient)[k] * m->ambient[k];
        if (model->sky) memset(frame.ambient, 0, 12);
        frame.ambient[3] = getenv("MKD_BAKED") ? atof(getenv("MKD_BAKED")) : 1;
        for (int k = 0; k < 3; k++) frame.shine[k] = m->shine[k] * m->shine_limit * lights->scenery_shine_color[k];
        frame.shine[3] = m->shine[0] > 0 ? m->shine[3] : 0;
        frame.second[0] = m->shadow_covers;
        SDL_PushGPUFragmentUniformData(c, 0, &frame, sizeof frame);
        SDL_GPUTextureSamplerBinding t[2] = {{b->textures[sub->material], sampler_for(m->sampling)},
                                             {b->shadows[sub->material], sampler_for(m->shadow_sampling)}};
        SDL_BindGPUFragmentSamplers(pass, 0, t, 2);
        for (int k = 0; k < (model->copy_count ? model->copy_count : 1); k++) {
            if (model->copy_count) memcpy(frame.world, model->copies[k], sizeof frame.world);
            SDL_PushGPUVertexUniformData(c, 0, &frame, sizeof frame);
            SDL_DrawGPUIndexedPrimitives(pass, sub->index_count, 1, sub->first_index, 0, 0);
        }
    }
}

/* ---- flat pictures ---- */

static SDL_GPUBuffer *sprite_vertices[2], *sprite_indices;
static SDL_GPUTransferBuffer* sprite_upload[2];
static int sprite_room[2], sprite_index_room;

static SDL_GPUGraphicsPipeline* sprite_pipeline(int on_top, int from, int to) {
    static struct { int key; SDL_GPUGraphicsPipeline* pipeline; } made[32];
    static SDL_GPUShader *vertex, *fragment;
    static int count;
    int key = on_top | from << 1 | to << 5;
    SDL_GPUGraphicsPipelineCreateInfo p = {0};
    SDL_GPUColorTargetDescription color = {0};
    SDL_GPUVertexBufferDescription buffer = {0, sizeof(SpriteVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    SDL_GPUVertexAttribute attributes[] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(SpriteVertex, pos)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(SpriteVertex, uv)},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(SpriteVertex, color)},
        {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(SpriteVertex, box)}};
    for (int i = 0; i < count; i++) if (made[i].key == key) return made[i].pipeline;
    if (count == 32) return made[0].pipeline;
    if (vertex == 0) {
        vertex = shader_from(sprite_source, sizeof sprite_source, "sprite_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
        fragment = shader_from(sprite_source, sizeof sprite_source, "sprite_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
        if (!vertex || !fragment) fail("sprite shaders");
    }
    p.vertex_shader = vertex; p.fragment_shader = fragment;
    p.vertex_input_state.vertex_buffer_descriptions = &buffer; p.vertex_input_state.num_vertex_buffers = 1;
    p.vertex_input_state.vertex_attributes = attributes; p.vertex_input_state.num_vertex_attributes = 4;
    p.multisample_state.sample_count = on_top ? SDL_GPU_SAMPLECOUNT_1 : SDL_GPU_SAMPLECOUNT_4;
    p.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    p.depth_stencil_state.enable_depth_test = !on_top;
    p.rasterizer_state.enable_depth_clip = !on_top;
    color.format = FINE;
    color.blend_state.enable_blend = true;
    color.blend_state.src_color_blendfactor = blend_factor(from); color.blend_state.dst_color_blendfactor = blend_factor(to);
    color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO; color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    p.target_info.color_target_descriptions = &color; p.target_info.num_color_targets = 1;
    p.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT; p.target_info.has_depth_stencil_target = !on_top;
    made[count].key = key;
    made[count].pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    if (made[count].pipeline == 0) fail("sprite pipeline");
    return made[count++].pipeline;
}

/* Before any drawing: this frame's corners, and pictures not seen before. */
static void send_sprites(SDL_GPUCommandBuffer* c, int which) {
    SpriteList* l = sprites(which);
    Uint32 size = l->quad_count * 4 * sizeof *l->corners;
    if (l->quad_count == 0) return;
    for (int i = 0; i < l->batch_count; i++) shared_texture(l->batches[i].pixels, l->batches[i].width, l->batches[i].height);
    if (l->quad_count > sprite_index_room) {
        Uint32* list = malloc((sprite_index_room = l->quad_count * 2) * 6 * sizeof *list);
        static const int corner[6] = {0, 1, 2, 0, 2, 3};
        for (int i = 0; i < sprite_index_room * 6; i++) list[i] = i / 6 * 4 + corner[i % 6];
        if (sprite_indices) SDL_ReleaseGPUBuffer(gpu, sprite_indices);
        sprite_indices = make_buffer(SDL_GPU_BUFFERUSAGE_INDEX, list, sprite_index_room * 6 * sizeof *list);
        free(list);
    }
    if (l->quad_count > sprite_room[which]) {
        Uint32 room = (sprite_room[which] = l->quad_count * 2) * 4 * sizeof *l->corners;
        SDL_GPUBufferCreateInfo b = {SDL_GPU_BUFFERUSAGE_VERTEX, room, 0};
        SDL_GPUTransferBufferCreateInfo t = {SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, room, 0};
        if (sprite_vertices[which]) { SDL_ReleaseGPUBuffer(gpu, sprite_vertices[which]); SDL_ReleaseGPUTransferBuffer(gpu, sprite_upload[which]); }
        sprite_vertices[which] = SDL_CreateGPUBuffer(gpu, &b); sprite_upload[which] = SDL_CreateGPUTransferBuffer(gpu, &t);
    }
    memcpy(SDL_MapGPUTransferBuffer(gpu, sprite_upload[which], true), l->corners, size);
    SDL_UnmapGPUTransferBuffer(gpu, sprite_upload[which]);
    SDL_GPUTransferBufferLocation from = {sprite_upload[which], 0};
    SDL_GPUBufferRegion to = {sprite_vertices[which], 0, size};
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(c);
    SDL_UploadToGPUBuffer(pass, &from, &to, true);
    SDL_EndGPUCopyPass(pass);
}

static void draw_sprites(SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, int which, const float vp[4][4]) {
    SpriteList* l = sprites(which);
    SDL_GPUBufferBinding vb = {sprite_vertices[which], 0}, ib = {sprite_indices, 0};
    if (l->quad_count == 0) return;
    for (int i = 0; i < l->batch_count; i++) {
        SpriteBatch* b = &l->batches[i];
        SDL_GPUTextureSamplerBinding t = {shared_texture(b->pixels, b->width, b->height), sampler_for(b->sampling)};
        SDL_BindGPUGraphicsPipeline(pass, sprite_pipeline(which, b->blend_from, b->blend_to));
        if (i == 0) { SDL_BindGPUVertexBuffers(pass, 0, &vb, 1); SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT); }
        SDL_PushGPUVertexUniformData(c, 0, vp, 64);
        SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
        SDL_DrawGPUIndexedPrimitives(pass, b->quads * 6, 1, b->first * 6, 0, 0);
    }
}

typedef struct Sorted { SceneModel* model; float depth; int at; } Sorted;
/* By the game's priority number, then far to near, then as listed. */
static int by_order(const void* a, const void* b) {
    const Sorted *x = a, *y = b;
    if (x->model->sky != y->model->sky) return y->model->sky - x->model->sky;      /* the backdrop goes before everything */
    if (x->model->order != y->model->order) return x->model->order - y->model->order;
    if (x->depth != y->depth) return x->depth > y->depth ? -1 : 1;
    return x->at - y->at;
}

/* Menus were made for a 4:3 screen: they stand in the middle of a wider one. */
static int narrow;
void renderer_narrow(int on) { narrow = on; }
static float shape_width(void) { return narrow && width * 3 > height * 4 ? height * 4 / 3.0f : width; }
static void middle(SDL_GPURenderPass* pass) {
    float wide = shape_width();
    int side = (int)((width - wide) / 2);
    SDL_SetGPUViewport(pass, &(SDL_GPUViewport){side, 0, wide, height, 0, 1});
    SDL_SetGPUScissor(pass, &(SDL_Rect){side, 0, (int)wide, height});
}
float renderer_shape(void) { return shape_width() / height; }

/* The game's order: by priority, and see-through parts from far to near. */
static void draw_scene(SDL_GPUCommandBuffer* c, SceneModel** models, int count, SceneLights* lights, const float vp[4][4]) {
    static Sorted* sorted;
    static int room;
    int n = 0;
    SDL_GPUColorTargetInfo color = {0};
    SDL_GPUDepthStencilTargetInfo z = {0};
    scene = lights;
    if (count > room) sorted = realloc(sorted, (room = count) * sizeof *sorted);
    for (int i = 0; i < count; i++) if (models[i]->mesh->gpu == 0) models[i]->mesh->gpu = upload(models[i]); else follow_pictures(models[i]);

    send_sprites(c, 0); send_sprites(c, 1);
    SceneModel* casters[2];
    int shadows = 0, laid = 0;
    if (lights->shadow_strength > 0 && fabsf(lights->shadow_axes[2][1]) > 0.05f)
        for (int i = 0; i < count && shadows < 2; i++) if (models[i]->casts_shadow && !models[i]->hidden) {
            draw_outline(c, models[i], lights, shadow_maps[shadows]);
            casters[shadows++] = models[i];
        }

    color.texture = target; color.resolve_texture = resolved;
    color.load_op = SDL_GPU_LOADOP_CLEAR; color.store_op = SDL_GPU_STOREOP_RESOLVE;
    color.clear_color = (SDL_FColor){lights->back[0], lights->back[1], lights->back[2], 1};
    z.texture = depth; z.clear_depth = 1; z.load_op = SDL_GPU_LOADOP_CLEAR; z.store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &color, 1, &z);
    middle(pass);
    for (int i = 0; i < count; i++) {
        SceneModel* m = models[i];
        float d = 0;
        if (m->hidden) continue;
        if (m->order == 0x12) {     /* see-through: clip w is the distance along the camera's view */
            d = vp[3][3] + m->depth_bias;
            for (int k = 0; k < 3; k++) d += vp[k][3] * m->world[3][k];
        }
        sorted[n++] = (Sorted){m, d, i};
    }
    qsort(sorted, n, sizeof *sorted, by_order);
    int marked = 0;
    for (int i = 0; i <= n; i++) {
        if (!marked && (i == n || sorted[i].model->order >= 0x12 && !sorted[i].model->sky)) {
            marked = marked_turn = 1;
            for (int k = 0; k < i; k++) if (!sorted[k].model->scenery) draw_fighter(c, pass, sorted[k].model, sorted[k].model->lights ? sorted[k].model->lights : lights, vp);
            marked_turn = 0;
        }
        if (i == n) break;
        if (sorted[i].model->order > SHADOW_ORDER && !sorted[i].model->sky) while (laid < shadows) { draw_shadow(c, pass, casters[laid], lights, shadow_maps[laid], vp); laid++; }
        (sorted[i].model->scenery ? draw_scenery : draw_fighter)(c, pass, sorted[i].model, sorted[i].model->lights ? sorted[i].model->lights : lights, vp);
    }
    draw_sprites(c, pass, 0, vp);
    SDL_EndGPURenderPass(pass);
    if (sprites(1)->quad_count) {
        static const float flat[4][4] = {{2, 0, 0, 0}, {0, -2, 0, 0}, {0, 0, 1, 0}, {-1, 1, 0, 1}};
        color = (SDL_GPUColorTargetInfo){0};
        color.texture = resolved; color.load_op = SDL_GPU_LOADOP_LOAD; color.store_op = SDL_GPU_STOREOP_STORE;
        pass = SDL_BeginGPURenderPass(c, &color, 1, 0);
        middle(pass);
        draw_sprites(c, pass, 1, flat);
        SDL_EndGPURenderPass(pass);
    }
}

/* The PS2 game shows every picture, health bars and all, a little flatter and lighter: x 122/128 + 14. */
static float level[4] = {122 / 128.0f, 14 / 255.0f};
void renderer_deep_blacks(void) { level[0] = 1; level[1] = 0; }

/* Puts the picture on a screen or into a file, as large as fits. */
static void finish(SDL_GPUCommandBuffer* c, SDL_GPUTexture* to, SDL_GPUTextureFormat format, Uint32 w, Uint32 h) {
    static SDL_GPUGraphicsPipeline* made[2];
    static SDL_GPUTextureFormat made_for[2];
    static SDL_GPUSampler* edge;
    int which = made_for[0] == format || made[0] == 0 ? 0 : 1;
    if (made[which] == 0 || made_for[which] != format) {
        SDL_GPUGraphicsPipelineCreateInfo p = {0};
        SDL_GPUColorTargetDescription color = {format};
        SDL_GPUSamplerCreateInfo s = {0};
        p.vertex_shader = shader_from(shadow_source, sizeof shadow_source, "soft_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
        p.fragment_shader = shader_from(shadow_source, sizeof shadow_source, "finish_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
        p.target_info.color_target_descriptions = &color; p.target_info.num_color_targets = 1;
        made[which] = SDL_CreateGPUGraphicsPipeline(gpu, &p); made_for[which] = format;
        SDL_ReleaseGPUShader(gpu, p.vertex_shader); SDL_ReleaseGPUShader(gpu, p.fragment_shader);
        s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
        s.address_mode_u = s.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        if (edge == 0) edge = SDL_CreateGPUSampler(gpu, &s);
        if (made[which] == 0) { fail("the last step"); return; }
    }
    SDL_GPUColorTargetInfo target_info = {0};
    float k = SDL_min((float)w / width, (float)h / height);
    SDL_GPUViewport view = {(w - width * k) / 2, (h - height * k) / 2, width * k, height * k, 0, 1};
    SDL_GPUTextureSamplerBinding t = {resolved, edge};
    target_info.texture = to; target_info.load_op = SDL_GPU_LOADOP_CLEAR; target_info.store_op = SDL_GPU_STOREOP_STORE;
    target_info.clear_color.a = 1;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &target_info, 1, 0);
    SDL_SetGPUViewport(pass, &view);
    SDL_BindGPUGraphicsPipeline(pass, made[which]);
    SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
    SDL_PushGPUFragmentUniformData(c, 0, level, sizeof level);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

void renderer_draw(SceneModel** models, int count, SceneLights* lights, const float vp[4][4]) {
    extern int display_off;
    SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(gpu);
    SceneLights dark;
    if (display_off) {
        dark = *lights; memset(dark.back, 0, sizeof dark.back); lights = &dark;
        count = 0; sprites_clear(0); sprites_clear(1);
    }
    draw_scene(c, models, count, lights, vp);
    if (window) {
        SDL_GPUTexture* screen; Uint32 w, h;
        if (SDL_WaitAndAcquireGPUSwapchainTexture(c, window, &screen, &w, &h) && screen)
            finish(c, screen, SDL_GetGPUSwapchainTextureFormat(gpu, window), w, h);
    }
    SDL_SubmitGPUCommandBuffer(c);
}

/* Average time from handing over a frame to the GPU finishing it. */
double renderer_gpu_ms(int frames, SceneModel** models, int count, SceneLights* lights, const float vp[4][4]) {
    Uint64 total = 0;
    for (int i = 0; i < frames + 20; i++) {
        SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(gpu);
        Uint64 t = SDL_GetTicksNS();
        draw_scene(c, models, count, lights, vp);
        SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(c);
        SDL_WaitForGPUFences(gpu, true, &f, 1);
        SDL_ReleaseGPUFence(gpu, f);
        if (i >= 20) total += SDL_GetTicksNS() - t;    /* skip warm-up */
    }
    return total / 1e6 / frames;
}

int renderer_save(const char* path) {
    SDL_GPUTransferBufferCreateInfo t = {SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, width * height * 4, 0};
    SDL_GPUTransferBuffer* down = SDL_CreateGPUTransferBuffer(gpu, &t);
    SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUTexture* finished = surface(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, 1);
    finish(c, finished, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, width, height);
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(c);
    SDL_GPUTextureRegion from = {0};
    SDL_GPUTextureTransferInfo to = {0};
    from.texture = finished; from.w = width; from.h = height; from.d = 1;
    to.transfer_buffer = down;
    SDL_DownloadFromGPUTexture(pass, &from, &to);
    SDL_EndGPUCopyPass(pass);
    SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(c);
    SDL_WaitForGPUFences(gpu, true, &f, 1);
    SDL_ReleaseGPUFence(gpu, f);
    void* pixels = SDL_MapGPUTransferBuffer(gpu, down, false);
    SDL_Surface* s = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32, pixels, width * 4);
    int good = SDL_SavePNG(s, path);
    SDL_DestroySurface(s);
    SDL_UnmapGPUTransferBuffer(gpu, down);
    SDL_ReleaseGPUTransferBuffer(gpu, down);
    SDL_ReleaseGPUTexture(gpu, finished);
    return good ? 1 : fail("saving the picture");
}

int renderer_width(void) { return width; }
int renderer_height(void) { return height; }
void renderer_stop(void) { SDL_WaitForGPUIdle(gpu); SDL_DestroyGPUDevice(gpu); if (window) SDL_DestroyWindow(window); SDL_Quit(); }
