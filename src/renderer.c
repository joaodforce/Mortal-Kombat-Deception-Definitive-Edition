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
#include "rewind.h"
#include "movies.h"
#include "shaders/built.h"
#ifdef _WIN32
#include "windows_host.h"
#endif

typedef struct VertexFrame {
    float view_projection[4][4], world[4][4];
    float light_dir[2][4], light_color[2][4];
    float half_right[4], half_up[4], ambient[4], point_at[2][4], point_color[2][4], eye[4];
} VertexFrame;

typedef struct SceneryFrame { float view_projection[4][4], world[4][4], color[4], ambient[4], slide[4], fog[4], fog_range[4], point_at[2][4], point_color[2][4], lamp_dir[4], lamp_color[4], half_right[4], half_up[4], shine[4], opening[4], seen_from[4]; float second[4], lamp2_dir[4], lamp2_color[4]; } SceneryFrame;

typedef struct Surface { float color[4], ambient[4], shine[4], mirrors[4], eyes[4], gaze[4], glare[4], slide[4], around[4]; } Surface;

typedef struct ModelBuffers { SDL_GPUBuffer *vertices, *indices; int *textures, *shadows; /* places in known */ const unsigned char **pictures, **shadow_pictures; const NativeMesh* of; const void* made_from; size_t bytes; int materials; char stale, *full, *full_pictures; float chin; /* pieces painted at full strength, and materials whose picture has no hole; how high a fighter's head begins, before any bone moves it */ } ModelBuffers;

static SDL_Window* window;
static SDL_GPUDevice* gpu;
static int hdr;             /* the picture has room for light brighter than white, see shaders.glsl; each kind of picture has its own pipelines */
static SDL_GPUGraphicsPipeline* skin_pipelines[2];
static SDL_GPUTexture *target, *resolved, *depth;
#define FINE (hdr ? SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM : SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM)     /* with 8 bits, a dark arena shows coloured bands; the screen gets it with the last step mixed */
static SDL_GPUSampler *sampler, *mirror_sampler;
static SDL_GPUSampler* samplers[16];    /* by wrap mode */
static SDL_GPUGraphicsPipeline* glow_pipelines[2];
static SDL_GPUGraphicsPipeline* clear_pipelines[2][2][2];     /* see-through models lit like fighters: added or mixed, hiding what is behind or not */
static SDL_GPUShader *scenery_vertex, *scenery_fragments[2], *solid_fragments[2];
static float baked = 1;      /* for tests: how much of the painted light to keep */
static int width, height, asked_w, asked_h;      /* the picture's size, and the one it was asked for at 16:9 */

#ifdef _WIN32
#define SHADERS (SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC)
#else
#define SHADERS SDL_GPU_SHADERFORMAT_MSL
#endif

static int fail(const char* what) { fprintf(stderr, "%s: %s\n", what, SDL_GetError()); return 0; }

/* shaders/shaders.glsl has them all; tools/shaders.py writes built.h from it. */
static SDL_GPUShader* shader(const char* name, SDL_GPUShaderStage stage, int uniforms, int samplers) {
    SDL_GPUShaderCreateInfo info = {0};
    SDL_GPUShader* made;
    void* compiled = 0;
    int i = 0;
    while (strcmp(built_shaders[i].name, name)) i++;
    info.stage = stage; info.num_uniform_buffers = uniforms; info.num_samplers = samplers;
#ifdef _WIN32
    if (SDL_GetGPUShaderFormats(gpu) & SDL_GPU_SHADERFORMAT_SPIRV) {
        info.format = SDL_GPU_SHADERFORMAT_SPIRV; info.entrypoint = "main";
        info.code = (const Uint8*)built_shaders[i].spirv; info.code_size = built_shaders[i].spirv_size;
    } else {
        info.format = SDL_GPU_SHADERFORMAT_DXBC; info.entrypoint = "main";
        info.code = compiled = windows_compile(built_shaders[i].text, built_shaders[i].text_size - 1, name, stage == SDL_GPU_SHADERSTAGE_VERTEX ? "vs_5_1" : "ps_5_1", &info.code_size);
        if (compiled == 0) return 0;
    }
#else
    info.format = SDL_GPU_SHADERFORMAT_MSL; info.entrypoint = "main0";
    info.code = (const Uint8*)built_shaders[i].text; info.code_size = built_shaders[i].text_size;
#endif
    made = SDL_CreateGPUShader(gpu, &info);
    free(compiled);
    return made;
}

/* The engine's blend codes, 1 zero to 10 inverse destination colour. */
static SDL_GPUBlendFactor blend_factor(int code) {
    static const SDL_GPUBlendFactor f[] = {SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE,
        SDL_GPU_BLENDFACTOR_SRC_COLOR, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR, SDL_GPU_BLENDFACTOR_SRC_ALPHA,
        SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_GPU_BLENDFACTOR_DST_ALPHA, SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA,
        SDL_GPU_BLENDFACTOR_DST_COLOR, SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR};
    return f[code > 0 && code < 11 ? code : 0];
}

enum { SOLID, MIXED, ADDED, ADDED_WHOLE };
static int blend_kind(int from, int to) { return to == 2 && from == 5 ? ADDED : to == 2 && from == 2 ? ADDED_WHOLE : MIXED; }
/* How a picture's alpha is kept: with HDR it is light, which comes with what is added and goes behind what covers it. The
   shaders for added things have done the multiplying already. */
static void set_blend(SDL_GPUColorTargetBlendState* b, int from, int to) {
    int kind = blend_kind(from, to);
    b->enable_blend = true; b->color_blend_op = b->alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    b->src_color_blendfactor = blend_factor(from); b->dst_color_blendfactor = blend_factor(to);
    b->src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO; b->dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    if (hdr && kind == MIXED && to == 6) { b->src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_CONSTANT_COLOR; b->dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA; }     /* glare() */
    if (hdr && kind != MIXED) b->src_color_blendfactor = b->src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
}

/* What is mixed with what is behind it gives no light, unless it is a flame. Its alpha is needed for the mixing, so the light goes here. */
static void glare(SDL_GPURenderPass* pass, float much) { SDL_SetGPUBlendConstants(pass, (SDL_FColor){0, 0, 0, much / 16}); }

/* One pipeline for each combination of settings the scenery uses, made when first needed. */
static SDL_GPUGraphicsPipeline* scenery_pipeline(const SceneModel* m, int solid) {
    static struct { int key; SDL_GPUGraphicsPipeline* pipeline; } made[128];
    static int count;
    int from = m->blend_from ? m->blend_from : 5, to = m->blend_to ? m->blend_to : 6;
    int key = from | to << 4 | (m->two_sided != 0) << 8 | (m->no_depth_test != 0) << 9 | (m->no_depth_write != 0) << 10 | solid << 11 | (m->sky == 2) << 12 | hdr << 13;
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
    if (count == 128) return made[0].pipeline;
    p.vertex_shader = scenery_vertex; p.fragment_shader = solid ? solid_fragments[hdr] : scenery_fragments[hdr && blend_kind(from, to) != MIXED];
    p.vertex_input_state.vertex_buffer_descriptions = &buffer;
    p.vertex_input_state.num_vertex_buffers = 1;
    p.vertex_input_state.vertex_attributes = attributes;
    p.vertex_input_state.num_vertex_attributes = 5;
    p.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_4;
    p.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    p.depth_stencil_state.enable_depth_test = !m->no_depth_test;
    p.depth_stencil_state.enable_depth_write = !m->no_depth_write;
    p.rasterizer_state.enable_depth_clip = m->sky != 2;
    p.rasterizer_state.cull_mode = m->two_sided ? SDL_GPU_CULLMODE_NONE : SDL_GPU_CULLMODE_BACK;
    p.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    color.format = FINE;
    set_blend(&color.blend_state, from, to); color.blend_state.enable_blend = !solid;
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
static SDL_GPUGraphicsPipeline *outline_pipeline, *soft_pipeline, *floor_pipelines[2];
static SDL_GPUTexture *outline_target, *outline, *shadow_maps[STAGE_FIGHTERS];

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
    for (int i = 0; i < STAGE_FIGHTERS; i++) if ((shadow_maps[i] = SDL_CreateGPUTexture(gpu, &t)) == 0) return 0;

    p.vertex_shader = shader("outline_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 4, 0);
    p.fragment_shader = shader("outline_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    if (!p.vertex_shader || !p.fragment_shader) return 0;
    p.depth_stencil_state.enable_depth_test = p.depth_stencil_state.enable_depth_write = false;
    p.rasterizer_state.enable_depth_clip = false;
    p.target_info.color_target_descriptions = &color;
    p.target_info.has_depth_stencil_target = false;
    outline_pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);

    p.vertex_input_state = (SDL_GPUVertexInputState){0};
    p.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    p.vertex_shader = shader("soft_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
    p.fragment_shader = shader("soft_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
    if (!p.vertex_shader || !p.fragment_shader) return 0;
    soft_pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);

    return outline_pipeline && soft_pipeline && outline_target && outline;
}

static void middle(SDL_GPURenderPass* pass);
/* ---- the shadows of Konquest's townspeople: flat copies of them on the ground, the same darkness where parts overlap ---- */

static SDL_GPUTexture *surface(SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int samples), *marks_target, *marks;
static SDL_GPUGraphicsPipeline *marks_pipeline, *ground_pipelines[2];
static SDL_GPUGraphicsPipelineCreateInfo like_fighter;
static SDL_GPUVertexBufferDescription fighter_buffer;
static SDL_GPUVertexAttribute fighter_attributes[6];

static int start_marks(void) {
    SDL_GPUGraphicsPipelineCreateInfo p = like_fighter;
    SDL_GPUColorTargetDescription color = {SDL_GPU_TEXTUREFORMAT_R8_UNORM};
    if (marks_pipeline && marks) return 1;
    if (marks_pipeline) goto surfaces;
    p.vertex_input_state.vertex_buffer_descriptions = &fighter_buffer; p.vertex_input_state.vertex_attributes = fighter_attributes;
    p.vertex_shader = shader("outline_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 4, 0);
    p.fragment_shader = shader("outline_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    if (!p.vertex_shader || !p.fragment_shader) return 0;
    p.depth_stencil_state.enable_depth_test = p.depth_stencil_state.enable_depth_write = false;
    p.rasterizer_state.enable_depth_clip = false;
    color.blend_state.enable_blend = true;  color.blend_state.color_blend_op = color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    color.blend_state.src_color_blendfactor = color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_CONSTANT_COLOR;
    color.blend_state.dst_color_blendfactor = color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    p.target_info.color_target_descriptions = &color; p.target_info.has_depth_stencil_target = false;
    marks_pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);

surfaces:
    marks_target = surface(SDL_GPU_TEXTUREFORMAT_R8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, 4);
    marks = surface(SDL_GPU_TEXTUREFORMAT_R8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, 1);
    return marks_pipeline && marks_target && marks;
}

static SDL_GPUTexture* surface(SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int samples) {
    SDL_GPUTextureCreateInfo info = {0};
    info.format = format; info.usage = usage;
    info.width = width; info.height = height;
    info.layer_count_or_depth = 1; info.num_levels = 1;
    info.sample_count = samples == 4 ? SDL_GPU_SAMPLECOUNT_4 : SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture(gpu, &info);
}

/* The surfaces of the picture and what draws the fighters into them, for a picture with or without HDR. */
static int start_picture(void) {
    SDL_GPUGraphicsPipelineCreateInfo p = like_fighter;
    SDL_GPUColorTargetDescription color = {0};
    if (target) SDL_ReleaseGPUTexture(gpu, target);
    if (resolved) SDL_ReleaseGPUTexture(gpu, resolved);
    target = surface(FINE, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, 4);
    resolved = surface(FINE, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, 1);
    if (!target || !resolved) return fail("render surfaces");
    if (skin_pipelines[hdr]) return 1;
    p.vertex_input_state.vertex_buffer_descriptions = &fighter_buffer; p.vertex_input_state.vertex_attributes = fighter_attributes;
    p.target_info.color_target_descriptions = &color;
    color.format = FINE;
    SDL_GPUShader* skin = shader("skin_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 4, 0);
    SDL_GPUShader* plain = shader(hdr ? "skin_over_fragment" : "skin_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* glow = shader(hdr ? "skin_glow_fragment" : "skin_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* clear[2] = {shader(hdr ? "clear_glow_fragment" : "clear_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2), shader("clear_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2)};
    if (!skin || !plain || !glow || !clear[0] || !clear[1]) return fail("shaders");
    p.vertex_shader = skin; p.fragment_shader = plain;
    if ((skin_pipelines[hdr] = SDL_CreateGPUGraphicsPipeline(gpu, &p)) == 0) return fail("pipeline");
    /* sword trails: added to what is behind them */
    p.depth_stencil_state.enable_depth_write = false; p.fragment_shader = glow;
    set_blend(&color.blend_state, 2, 2);
    if ((glow_pipelines[hdr] = SDL_CreateGPUGraphicsPipeline(gpu, &p)) == 0) return fail("glow pipeline");
    for (int mixed = 0; mixed < 2; mixed++) for (int hides = 0; hides < 2; hides++) {
        set_blend(&color.blend_state, 5, mixed ? 6 : 2);
        p.fragment_shader = clear[mixed]; p.depth_stencil_state.enable_depth_write = hides;
        if ((clear_pipelines[hdr][mixed][hides] = SDL_CreateGPUGraphicsPipeline(gpu, &p)) == 0) return fail("see-through pipeline");
    }
    SDL_ReleaseGPUShader(gpu, skin); SDL_ReleaseGPUShader(gpu, plain); SDL_ReleaseGPUShader(gpu, glow); SDL_ReleaseGPUShader(gpu, clear[0]); SDL_ReleaseGPUShader(gpu, clear[1]);

    /* shadows: a square with a picture of one on it, and those of Konquest's townspeople */
    p = like_fighter;
    p.vertex_input_state = (SDL_GPUVertexInputState){0};
    p.vertex_shader = shader("floor_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    p.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
    p.depth_stencil_state.enable_depth_write = false;
    p.target_info.color_target_descriptions = &color;
    set_blend(&color.blend_state, 1, 6);
    p.fragment_shader = shader("floor_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    if (!p.vertex_shader || !p.fragment_shader) return fail("shaders");
    floor_pipelines[hdr] = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    p.vertex_shader = shader("marks_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    p.fragment_shader = shader("marks_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
    if (!p.vertex_shader || !p.fragment_shader) return fail("shaders");
    ground_pipelines[hdr] = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    return floor_pipelines[hdr] && ground_pipelines[hdr] ? 1 : fail("shadows");
}

#ifdef MKD_PHONE
static const SDL_WindowFlags WHOLE_SCREEN = SDL_WINDOW_FULLSCREEN;       /* without the clock and the battery on top */
#else
static const SDL_WindowFlags WHOLE_SCREEN = 0;
#endif
int renderer_start(int w, int h, int show_window) {
    SDL_GPUGraphicsPipelineCreateInfo p = {0};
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

    width = asked_w = w; height = asked_h = h;
    if (getenv("MKD_BAKED")) baked = atof(getenv("MKD_BAKED"));
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return fail("video");
    gpu = SDL_CreateGPUDevice(SHADERS, getenv("MKD_GPU_DEBUG") != 0, 0);
    if (gpu == 0) return fail("graphics device");
    if (show_window) {
        window = SDL_CreateWindow("Mortal Kombat: Deception", 1280, 720,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (show_window == 2 ? SDL_WINDOW_HIDDEN : 0) | WHOLE_SCREEN);
        if (window == 0 || !SDL_ClaimWindowForGPUDevice(gpu, window)) return fail("window");
    }
    depth = surface(SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, 4);
    if (!depth) return fail("render surfaces");

    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
    s.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    s.max_lod = 16; s.enable_anisotropy = true; s.max_anisotropy = 8;
    sampler = SDL_CreateGPUSampler(gpu, &s);
    s.enable_anisotropy = false; s.max_anisotropy = 0; s.address_mode_u = s.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    mirror_sampler = SDL_CreateGPUSampler(gpu, &s);

    p.vertex_input_state.vertex_buffer_descriptions = &buffer;
    p.vertex_input_state.num_vertex_buffers = 1;
    p.vertex_input_state.vertex_attributes = attributes;
    p.vertex_input_state.num_vertex_attributes = 6;
    p.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_4;
    p.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    p.depth_stencil_state.enable_depth_test = true;
    p.depth_stencil_state.enable_depth_write = true;
    p.rasterizer_state.enable_depth_clip = true;
    p.target_info.num_color_targets = 1;
    p.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    p.target_info.has_depth_stencil_target = true;
    like_fighter = p; fighter_buffer = buffer; memcpy(fighter_attributes, attributes, sizeof fighter_attributes);
    if (!start_picture()) return 0;
    p.vertex_input_state.vertex_buffer_descriptions = &fighter_buffer; p.vertex_input_state.vertex_attributes = fighter_attributes;
    if (!start_shadows(&p)) return fail("shadows");
    scenery_vertex = shader("scenery_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    for (int i = 0; i < 2; i++) {
        scenery_fragments[i] = shader(i ? "scenery_glow_fragment" : "scenery_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
        solid_fragments[i] = shader(i ? "solid_over_fragment" : "solid_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    }
    if (!scenery_vertex || !scenery_fragments[0] || !scenery_fragments[1] || !solid_fragments[0] || !solid_fragments[1]) return fail("scenery shaders");
    return 1;
}

/* Everything goes to the graphics card through one area, many things at a time. A buffer for each would have SDL tidy up
   the card's memory while it is in use, which now and then left a texture black with Vulkan. */
enum { STAGING = 16 << 20 };
static SDL_GPUTransferBuffer* staging;
static SDL_GPUCommandBuffer* loading;
static Uint32 staged;

static void send_loaded(void) {
    if (loading) SDL_SubmitGPUCommandBuffer(loading);
    loading = 0; staged = 0;
}

/* Puts the data in the area: afterwards `loading` can copy it from there. */
static SDL_GPUTransferBufferLocation stage(const void* data, Uint32 size, SDL_GPUTransferBuffer** own) {
    SDL_GPUTransferBufferCreateInfo t = {SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size > STAGING ? size : STAGING, 0};
    SDL_GPUTransferBufferLocation at = {0};
    if (staging == 0) { SDL_GPUTransferBufferCreateInfo usual = t; usual.size = STAGING; staging = SDL_CreateGPUTransferBuffer(gpu, &usual); }
    *own = size > STAGING ? SDL_CreateGPUTransferBuffer(gpu, &t) : 0;
    if (*own == 0 && staged + size > STAGING) send_loaded();
    if (loading == 0) loading = SDL_AcquireGPUCommandBuffer(gpu);
    at.transfer_buffer = *own ? *own : staging; at.offset = *own ? 0 : staged;
    memcpy((char*)SDL_MapGPUTransferBuffer(gpu, at.transfer_buffer, *own == 0 && staged == 0) + at.offset, data, size);
    SDL_UnmapGPUTransferBuffer(gpu, at.transfer_buffer);
    if (*own == 0) staged += (size + 511) & ~511u;
    return at;
}

static SDL_GPUBuffer* make_buffer(SDL_GPUBufferUsageFlags usage, const void* data, Uint32 size) {
    SDL_GPUBufferCreateInfo info = {usage, size, 0};
    SDL_GPUBuffer* b = SDL_CreateGPUBuffer(gpu, &info);
    SDL_GPUTransferBuffer* own;
    SDL_GPUTransferBufferLocation from = stage(data, size, &own);
    SDL_GPUBufferRegion to = {b, 0, size};
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(loading);
    SDL_UploadToGPUBuffer(pass, &from, &to, false);
    SDL_EndGPUCopyPass(pass);
    if (own) SDL_ReleaseGPUTransferBuffer(gpu, own);
    return b;
}

static void send_pixels(SDL_GPUTexture* texture, const unsigned char* pixels, int w, int h, int again) {
    SDL_GPUTransferBuffer* own;
    SDL_GPUTextureTransferInfo from = {0};
    SDL_GPUTextureRegion to = {0};
    SDL_GPUTransferBufferLocation at = stage(pixels, w * h * 4, &own);
    from.transfer_buffer = at.transfer_buffer; from.offset = at.offset;
    to.texture = texture; to.w = w; to.h = h; to.d = 1;
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(loading);
    SDL_UploadToGPUTexture(pass, &from, &to, again);
    SDL_EndGPUCopyPass(pass);
    if (own) SDL_ReleaseGPUTransferBuffer(gpu, own);
}
static void fill_texture(SDL_GPUTexture* texture, const unsigned char* pixels, int w, int h, int again) {
    send_pixels(texture, pixels, w, h, again);
    if (w > 1 || h > 1) SDL_GenerateMipmapsForGPUTexture(loading, texture);
}

static int level_count(int w, int h) { int n = 0; for (int m = w > h ? w : h; m; m >>= 1) n++; return n; }
static SDL_GPUTexture* empty_texture(int w, int h, int levels) {
    SDL_GPUTextureCreateInfo info = {0};
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    info.width = w; info.height = h; info.layer_count_or_depth = 1; info.num_levels = levels;
    return SDL_CreateGPUTexture(gpu, &info);
}
static SDL_GPUTexture* make_texture(const unsigned char* pixels, int w, int h) {
    static const unsigned char white[4] = {255, 255, 255, 255};
    if (pixels == 0) { pixels = white; w = h = 1; }
    SDL_GPUTexture* texture = empty_texture(w, h, level_count(w, h));
    fill_texture(texture, pixels, w, h, 0);
    return texture;
}

/* ---- the texture filter: textures twice as fine, made the first time they are drawn ---- */

typedef struct Known {
    const unsigned char* pixels; SDL_GPUTexture *texture, *finer;
    int w, h, sampling;
    char changed, full, moving;     /* full: no dot lets anything through; moving: a video */
} Known;
static Known* known;
static int known_count, filtering;

void renderer_filter(int on) { filtering = on; }

static SDL_GPUGraphicsPipeline* painter(const char* fragment) {
    SDL_GPUGraphicsPipelineCreateInfo p = {0};
    SDL_GPUColorTargetDescription color = {SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM};
    p.vertex_shader = shader("soft_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
    p.fragment_shader = shader(fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
    p.target_info.color_target_descriptions = &color; p.target_info.num_color_targets = 1;
    SDL_GPUGraphicsPipeline* made = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    SDL_ReleaseGPUShader(gpu, p.vertex_shader); SDL_ReleaseGPUShader(gpu, p.fragment_shader);
    if (made == 0) fail(fragment);
    return made;
}
static void paint(SDL_GPUTexture* to, SDL_GPUGraphicsPipeline* with, SDL_GPUTexture* from, SDL_GPUSampler* edges) {
    SDL_GPUColorTargetInfo color = {0};
    SDL_GPUTextureSamplerBinding t = {from, edges};
    color.texture = to; color.load_op = SDL_GPU_LOADOP_DONT_CARE; color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(loading, &color, 1, 0);
    SDL_BindGPUGraphicsPipeline(pass, with);
    SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

/* Only the finest level is new. From where the original's own size is enough, its own dots are seen, as ever. */
static SDL_GPUTexture* finer(const Known* k) {
    static SDL_GPUGraphicsPipeline *enlarge, *crisp;
    if (enlarge == 0) { enlarge = painter("enlarge_fragment"); crisp = painter("crisp_fragment"); }
    if (!enlarge || !crisp) return 0;
    int levels = level_count(k->w, k->h);
    SDL_GPUSampler* edges = sampler_for(k->sampling);
    SDL_GPUTexture *smooth = empty_texture(k->w * 2, k->h * 2, 1), *out = empty_texture(k->w * 2, k->h * 2, levels + 1);
    if (smooth == 0 || out == 0) { fail("a finer texture"); if (smooth) SDL_ReleaseGPUTexture(gpu, smooth); if (out) SDL_ReleaseGPUTexture(gpu, out); return 0; }
    if (loading == 0) loading = SDL_AcquireGPUCommandBuffer(gpu);
    paint(smooth, enlarge, k->texture, edges);
    paint(out, crisp, smooth, edges);
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(loading);
    for (int i = 0; i < levels; i++) {
        SDL_GPUTextureLocation from = {k->texture, i}, to = {out, i + 1};
        SDL_CopyGPUTextureToTexture(pass, &from, &to, SDL_max(k->w >> i, 1), SDL_max(k->h >> i, 1), 1, false);
    }
    SDL_EndGPUCopyPass(pass);
    SDL_ReleaseGPUTexture(gpu, smooth);
    return out;
}

/* The texture to draw with. */
static SDL_GPUTexture* pick(int i) {
    Known* k = &known[i];
    if (!filtering || k->pixels == 0 || k->moving || k->w < 4 || k->h < 4) return k->texture;
    if (k->finer == 0) k->finer = finer(k);
    return k->finer ? k->finer : k->texture;
}

static ModelBuffers** sent;
static int sent_count;

/* A cut-out picture has some colour, mostly white or black, where nothing shows. Enlarging a picture mixes neighbours, and
   that colour would line the edges. So what does not show takes the colour of what shows next to it. */
static int cut_out;         /* the picture to send is one that lies on the screen by its alpha */
static unsigned char* clean_edges(const unsigned char* pixels, int w, int h) {
    unsigned char *to = malloc((size_t)w * h * 4), *shows = malloc((size_t)w * h);
    int* edge = malloc((size_t)w * h * sizeof *edge);
    memcpy(to, pixels, (size_t)w * h * 4);
    for (int i = 0; i < w * h; i++) shows[i] = pixels[i * 4 + 3];
    for (int round = 0; round < 2; round++) {
        int count = 0;
        for (int i = 0; i < w * h; i++) if (shows[i] == 0) {
            int x = i % w, y = i / w, sum[3] = {0, 0, 0}, all = 0;
            for (int v = y > 0 ? y - 1 : 0; v <= y + 1 && v < h; v++) for (int u = x > 0 ? x - 1 : 0; u <= x + 1 && u < w; u++) {
                int k = v * w + u, much = shows[k];
                for (int c = 0; c < 3; c++) sum[c] += to[k * 4 + c] * much;
                all += much;
            }
            if (all == 0) continue;
            for (int c = 0; c < 3; c++) to[i * 4 + c] = sum[c] / all;
            edge[count++] = i;
        }
        for (int i = 0; i < count; i++) shows[edge[i]] = 1;
    }
    free(shows); free(edge);
    return to;
}

#define GONE ((const unsigned char*)1)      /* a place in known that is free again */
/* Scenery parts share pictures, so each is sent once. */
static int shared_texture(const unsigned char* pixels, int w, int h, int sampling) {
    for (int i = 0; i < known_count; i++) if (known[i].pixels == pixels) {
        if (known[i].changed) { known[i].changed = 0; fill_texture(known[i].texture, pixels, w, h, 1); }
        return i;
    }
    int at = 0;
    while (at < known_count && known[at].pixels != GONE) at++;
    if (at == known_count) known = realloc(known, ++known_count * sizeof *known);
    Known* k = &known[at];
    *k = (Known){pixels, 0, 0, w, h, sampling, 0, 1};
    for (int i = 0; pixels && i < w * h; i++) if (pixels[i * 4 + 3] != 255) { k->full = 0; break; }
    unsigned char* clean = cut_out && pixels && !k->full ? clean_edges(pixels, w, h) : 0;
    k->texture = make_texture(clean ? clean : pixels, w, h);
    free(clean);
    return at;
}

/* What a changed picture lets through is not looked at again, so it no longer counts as full. */
void renderer_changed(const unsigned char* pixels) { for (int i = 0; i < known_count; i++) if (known[i].pixels == pixels) known[i].changed = known[i].moving = 1, known[i].full = 0; }

static int wraps(const SceneModel* model, const SceneMaterial* m) { return model->scenery || model->order >= 0x12 ? m->sampling : 0; }      /* as they are drawn below */

/* A material can change its picture while the game runs, as flames do. */
static void follow_pictures(SceneModel* model) {
    ModelBuffers* b = model->mesh->gpu;
    for (int i = 0; i < model->material_count; i++) {
        SceneMaterial* m = &model->materials[i];
        if (b->shadow_pictures[i] != m->shadow) { b->shadow_pictures[i] = m->shadow; b->shadows[i] = shared_texture(m->shadow, m->shadow_width, m->shadow_height, m->shadow_sampling); }
        if (b->pictures[i] == m->pixels) continue;
        b->pictures[i] = m->pixels;
        b->textures[i] = shared_texture(m->pixels, m->width, m->height, wraps(model, m)); b->full_pictures[i] = known[b->textures[i]].full;
    }
}

/* The lowest place of a fighter that moves with the head alone. What hangs from the head has bones of its own, and so has the neck. */
static float find_chin(const SceneModel* model) {
    float much[256] = {0}, chin = 1000;
    int head = 0;
    if (model->bone_count == 0) return chin;
    for (int turn = 0; turn < 2; turn++) {
        for (int i = 0; i < model->mesh->sub_count; i++) if (model->materials[model->mesh->subs[i].material].limb == 0) {
            const NativeSubMesh* sub = &model->mesh->subs[i];
            for (unsigned k = 0; k < sub->index_count; k++) {
                const NativeVertex* v = &model->mesh->vertices[model->mesh->indices[sub->first_index + k]];
                for (int w = 0; w < 3; w++) if (!turn) much[v->bone[w]] += v->weight[w]; else if (v->bone[w] == head && v->weight[w] > 0.9f) chin = fminf(chin, v->pos[1]);
            }
        }
        for (int i = 1; i < 256 && !turn; i++) if (much[i] > much[head]) head = i;
    }
    return chin;
}

static ModelBuffers* upload(SceneModel* model) {
    for (int i = 0; i < sent_count; i++) if (sent[i]->of == model->mesh && sent[i]->made_from == model->mesh->vertices && !sent[i]->stale) { model->mesh->gpu = sent[i]; follow_pictures(model); return sent[i]; }       /* sent before the game went back */
    ModelBuffers* b = calloc(1, sizeof *b);
    b->of = model->mesh; b->made_from = model->mesh->vertices; b->bytes = model->mesh->vertex_count * sizeof(NativeVertex); b->materials = model->material_count;
    sent = realloc(sent, (sent_count + 1) * sizeof *sent);
    sent[sent_count++] = b;
    b->vertices = make_buffer(SDL_GPU_BUFFERUSAGE_VERTEX, model->mesh->vertices, (model->mesh->vertex_count + !model->mesh->vertex_count) * sizeof(NativeVertex));
    b->indices = make_buffer(SDL_GPU_BUFFERUSAGE_INDEX, model->mesh->indices, (model->mesh->index_count + !model->mesh->index_count) * 4);      /* a few models are empty */
    b->textures = calloc(model->material_count, sizeof *b->textures);
    b->shadows = calloc(model->material_count, sizeof *b->shadows);
    b->pictures = calloc(model->material_count, sizeof *b->pictures);
    b->shadow_pictures = calloc(model->material_count, sizeof *b->shadow_pictures);
    b->full_pictures = calloc(model->material_count, 1);
    for (int i = 0; i < model->material_count; i++) {
        SceneMaterial* m = &model->materials[i];
        b->pictures[i] = m->pixels; b->shadow_pictures[i] = m->shadow;
        b->textures[i] = shared_texture(m->pixels, m->width, m->height, wraps(model, m)); b->full_pictures[i] = known[b->textures[i]].full;
        b->shadows[i] = shared_texture(m->shadow, m->shadow_width, m->shadow_height, m->shadow_sampling);
    }
    b->full = malloc(model->mesh->sub_count + 1);
    for (int i = 0; i < model->mesh->sub_count; i++) {
        const NativeSubMesh* sub = &model->mesh->subs[i];
        b->full[i] = 1;      /* 128 is full strength */
        for (unsigned k = 0; k < sub->index_count && b->full[i]; k++) b->full[i] = model->mesh->vertices[model->mesh->indices[sub->first_index + k]].color[3] >= 128;
    }
    b->chin = find_chin(model);
    return b;
}

/* It went to another shape. */
static void resend(ModelBuffers* b, NativeMesh* mesh) {
    SDL_GPUTransferBuffer* own;
    Uint32 size = mesh->vertex_count * sizeof(NativeVertex);
    if (size == 0) return;
    SDL_GPUTransferBufferLocation from = stage(mesh->vertices, size, &own);
    SDL_GPUBufferRegion to = {b->vertices, 0, size};
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(loading);
    SDL_UploadToGPUBuffer(pass, &from, &to, true);
    SDL_EndGPUCopyPass(pass);
    if (own) SDL_ReleaseGPUTransferBuffer(gpu, own);
}

/* After a snapshot is put back: other pictures and models may stand at the same addresses, so all are sent afresh. */
void renderer_forget(void) {
    send_loaded();
    for (int i = 0; i < known_count; i++) { if (known[i].texture) SDL_ReleaseGPUTexture(gpu, known[i].texture); if (known[i].finer) SDL_ReleaseGPUTexture(gpu, known[i].finer); }
    for (int i = 0; i < sent_count; i++) {
        SDL_ReleaseGPUBuffer(gpu, sent[i]->vertices); SDL_ReleaseGPUBuffer(gpu, sent[i]->indices);
        free(sent[i]->textures); free(sent[i]->shadows); free(sent[i]->pictures); free(sent[i]->shadow_pictures); free(sent[i]->full); free(sent[i]->full_pictures); free(sent[i]);
    }
    known_count = sent_count = 0;
}

static void dropped(ModelBuffers* b) { b->stale = 1; if (b->of->gpu == b) ((NativeMesh*)b->of)->gpu = 0; }

/* Online play goes back a few ticks, dozens of times a minute, so only what stood where the memory changed is sent again. */
void renderer_went_back(void) {
    for (int i = 0; i < known_count; i++) if (known[i].pixels > GONE && rewind_touched(known[i].pixels, (size_t)known[i].w * known[i].h * 4)) {
        for (int k = 0; k < sent_count; k++) for (int m = 0; m < sent[k]->materials; m++) {
            if (sent[k]->pictures[m] == known[i].pixels) sent[k]->pictures[m] = GONE;
            if (sent[k]->shadows[m] == i) dropped(sent[k]);
        }
        if (known[i].texture) SDL_ReleaseGPUTexture(gpu, known[i].texture);
        if (known[i].finer) SDL_ReleaseGPUTexture(gpu, known[i].finer);
        known[i] = (Known){.pixels = GONE};
    }
    for (int k = 0; k < sent_count; k++) {
        ModelBuffers* b = sent[k];
        if (b->stale || !(rewind_touched(b->of, sizeof *b->of) || rewind_touched(b->made_from, b->bytes))) continue;
        dropped(b);
    }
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

/* The bones without their last row, in the two blocks that shaders.glsl reads. */
static void use_bones(SDL_GPUCommandBuffer* c, const SceneModel* model) {
    static float rows[160][3][4];
    for (int b = 0; b < model->bone_count; b++) for (int i = 0; i < 3; i++) for (int k = 0; k < 4; k++) rows[b][i][k] = model->bones[b][k][i];
    SDL_PushGPUVertexUniformData(c, 2, rows[0], sizeof rows / 2);
    if (model->bone_count > 80) SDL_PushGPUVertexUniformData(c, 3, rows[80], sizeof rows / 2);
}

/* A limb that came off is drawn from its own place instead of the body's. */
static void use_limb(SDL_GPUCommandBuffer* c, VertexFrame* frame, const SceneModel* model, int limb) {
    memcpy(frame->world, limb >= 0 && (model->limbs_off >> limb & 1) ? model->limb_worlds[limb] : model->world, sizeof frame->world);
    SDL_PushGPUVertexUniformData(c, 0, frame, sizeof *frame);
}

static SceneLights* scene;      /* the glows are the same for everyone they reach */
static void place_glows(const SceneModel* model, float at[2][4], float color[2][4]) {
    memcpy(at, scene->point_at, sizeof scene->point_at); memcpy(color, scene->point_color, sizeof scene->point_color);
    if (!model->glowed_on) at[0][3] = at[1][3] = 0;
}

/* SpecularMaterialCalcMatrix: a highlight sits halfway between lamp and camera; a camera facing the light is folded back */
static Share shared[SHARES]; static int share_count;      /* 0: one view on all of the picture */
void renderer_shares(const Share* shares, int count) { share_count = count < 2 ? 0 : count; for (int i = 0; i < share_count; i++) shared[i] = shares[i]; }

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
    use_bones(c, model);
    memcpy(frame.eye, scene->eye_from, sizeof frame.eye);
    aim_highlight(share_count ? scene->eye_at : lights->eye_at, lights->shine_dir, frame.half_right, frame.half_up);
    SDL_PushGPUVertexUniformData(c, 0, &frame, sizeof frame);

    SDL_BindGPUGraphicsPipeline(pass, glows ? glow_pipelines[hdr] : model->order >= 0x12 ? clear_pipelines[hdr][model->blend_to != 2][!model->no_depth_write] : skin_pipelines[hdr]);
    bind_mesh(pass, b);
    unsigned char order[256];
    int pieces = piece_order(model, order), through = 0;
    int main_axis = 0;      /* depth is a + b / distance; b comes out of the camera's matrix */
    for (int k = 1; k < 3; k++) if (fabsf(vp[k][3]) > fabsf(vp[main_axis][3])) main_axis = k;
    float per_distance = vp[3][2] - vp[main_axis][2] / vp[main_axis][3] * vp[3][3];
    /* The console gives some pieces a step in depth, which is worth ever more the farther away they are: a few centimetres in a close fight,
       but 30 metres when an arena is first shown from afar, and robes came through the ground. From here on it stays the same length. */
    enum { STEP_REACH = 4 };
    float away = vp[3][3];
    for (int k = 0; k < 3; k++) away += vp[k][3] * model->world[3][k];
    if (away > STEP_REACH) per_distance *= STEP_REACH * STEP_REACH / (away * away);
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
        for (int k = 0; k < 3; k++) s.shine[k] = glows ? 0 : m->iced == 2 ? s.shine[k] : m->iced ? 0.4f : s.shine[k] * lights->shine_color[k];
        if (model->limbs_off) use_limb(c, &frame, model, m->limb);
        if (glows) for (int k = 0; k < 4; k++) s.ambient[k] = 1;
        memcpy(s.eyes, m->eyes, 16); memcpy(s.gaze, m->gaze, 16); memcpy(s.around, m->around, 16); memcpy(s.slide, m->slide, 16);
        s.glare[0] = m->glare > 0 ? m->glare : 1; s.glare[1] = glows; s.glare[2] = m->eye_kind; s.glare[3] = m->limb == 0 ? b->chin : 1000;
        if (hdr) glare(pass, 0);
        SDL_PushGPUVertexUniformData(c, 1, &s, sizeof s);
        s.mirrors[2] = !marked_turn ? 0 : j < pieces ? -1 : 1;      /* here: which side to draw */
        SDL_PushGPUFragmentUniformData(c, 0, &s, sizeof s);
        int mirror = shared_texture(m->mirror, m->mirror_width, m->mirror_height, 0x3300);      /* first: it can move the list */
        SDL_GPUTextureSamplerBinding t[2] = {{pick(b->textures[sub->material]), model->order >= 0x12 ? sampler_for(m->sampling) : sampler},
                                             {known[mirror].texture, mirror_sampler}};
        /* marked pieces come last and let what is behind them through, by their picture's alpha */
        if (m->blended && !through && !glows && model->order < 0x12) { through = 1; SDL_BindGPUGraphicsPipeline(pass, clear_pipelines[hdr][1][1]); }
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
    use_bones(c, model);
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

/* Before the scene: all of them as the camera sees them. Tells whether there are any. */
static int draw_marks(SDL_GPUCommandBuffer* c, SceneModel** models, int count, const float vp[4][4]) {
    static VertexFrame frame;
    SDL_GPURenderPass* pass = 0;
    for (int i = 0; i < count; i++) {
        SceneModel* model = models[i];
        float dark = model->materials ? model->materials[0].color[3] : 0;
        if (!model->flat_shadow || model->hidden || model->bones == 0 || dark <= 0 || !start_marks()) continue;
        use_bones(c, model);
        if (pass == 0) {
            SDL_GPUColorTargetInfo color = {0};
            color.texture = marks_target; color.resolve_texture = marks;
            color.load_op = SDL_GPU_LOADOP_CLEAR; color.store_op = SDL_GPU_STOREOP_RESOLVE;
            pass = SDL_BeginGPURenderPass(c, &color, 1, 0);
            middle(pass);
            SDL_BindGPUGraphicsPipeline(pass, marks_pipeline);
        }
        memcpy(frame.view_projection, vp, sizeof frame.view_projection); memcpy(frame.world, model->world, sizeof frame.world);
        SDL_PushGPUVertexUniformData(c, 0, &frame, sizeof frame);
        SDL_SetGPUBlendConstants(pass, (SDL_FColor){dark, dark, dark, dark});
        bind_mesh(pass, model->mesh->gpu);
        for (int k = 0; k < model->mesh->sub_count; k++)
            if (model->mesh->subs[k].index_count) SDL_DrawGPUIndexedPrimitives(pass, model->mesh->subs[k].index_count, 1, model->mesh->subs[k].first_index, 0, 0);
    }
    if (pass) SDL_EndGPURenderPass(pass);
    return pass != 0;
}

/* And on the ground, where nothing stands before it. */
static void lay_marks(SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, const float eye[3], const float vp[4][4]) {
    struct { float vp[4][4], corner[4][4]; } ground;
    SDL_GPUTextureSamplerBinding t = {marks, sampler_for(0x3300)};
    memcpy(ground.vp, vp, sizeof ground.vp);
    for (int i = 0; i < 4; i++) {
        ground.corner[i][0] = eye[0] + (i & 1 ? 60 : -60); ground.corner[i][1] = 0.02f; ground.corner[i][2] = eye[2] + (i & 2 ? 60 : -60); ground.corner[i][3] = 1;
    }
    glare(pass, 0);
    SDL_BindGPUGraphicsPipeline(pass, ground_pipelines[hdr]);
    SDL_PushGPUVertexUniformData(c, 0, &ground, sizeof ground);
    SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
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
    glare(pass, 0);
    SDL_BindGPUGraphicsPipeline(pass, floor_pipelines[hdr]);
    SDL_PushGPUVertexUniformData(c, 0, &floor, sizeof floor);
    SDL_PushGPUFragmentUniformData(c, 0, settings, sizeof settings);
    SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
}

/* The PS2's routine for unlit parts does not cut triangles at the screen's edge: it leaves out those with a corner behind the eye or outside
   the 4096 x 4096 dots around a picture of 640 x 448. That is why the green beam over a goal goes away when one stands in it. */
static int ps2_draws(const NativeMesh* mesh, unsigned first, const float world[4][4], const float vp[4][4]) {
    float wide = sqrtf(vp[0][0] * vp[0][0] + vp[1][0] * vp[1][0] + vp[2][0] * vp[2][0]), high = sqrtf(vp[0][1] * vp[0][1] + vp[1][1] * vp[1][1] + vp[2][1] * vp[2][1]);
    for (int i = 0; i < 3; i++) {
        const float* p = mesh->vertices[mesh->indices[first + i]].pos;
        float w[3], o[4];
        for (int k = 0; k < 3; k++) w[k] = world[0][k] * p[0] + world[1][k] * p[1] + world[2][k] * p[2] + world[3][k];
        for (int k = 0; k < 4; k++) o[k] = vp[0][k] * w[0] + vp[1][k] * w[1] + vp[2][k] * w[2] + vp[3][k];
        if (o[3] <= 0 || o[2] < 0 || fabsf(o[0]) * high / wide * 0.75f > o[3] * 2048 / 320 || fabsf(o[1]) > o[3] * 2048 / 224) return 0;
    }
    return 1;
}

static void draw_scenery(SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SceneModel* model, SceneLights* lights, const float vp[4][4]) {
    SceneryFrame frame;
    ModelBuffers* b = model->mesh->gpu;
    memcpy(frame.view_projection, vp, sizeof frame.view_projection);
    memcpy(frame.world, model->world, sizeof frame.world);
    memcpy(frame.fog, lights->fog, sizeof frame.fog);
    if (model->sky && model->sky != 3) frame.fog[3] = 0;
    memcpy(frame.opening, model->opening, sizeof frame.opening); memcpy(frame.seen_from, model->seen_from, sizeof frame.seen_from);
    float depth = lights->fog_to - lights->fog_from;
    frame.fog_range[0] = depth > 0 ? 1 / depth : 1; frame.fog_range[1] = lights->fog_to;
    place_glows(model, frame.point_at, frame.point_color);
    if (!model->lights && !model->sky && lights->lamp_at[3] > 0) { memcpy(frame.point_at[1], lights->lamp_at, 16); memcpy(frame.point_color[1], lights->lamp_color, 16); }
    if (model->lights) {
        memcpy(frame.lamp_dir, lights->dir[0], 16); memcpy(frame.lamp_color, lights->color[0], 16); memset(frame.lamp2_color, 0, 16);
    } else {
        memcpy(frame.lamp_dir, lights->scenery_dir[0], 16); memcpy(frame.lamp_color, lights->scenery_color[0], 16);
        memcpy(frame.lamp2_dir, lights->scenery_dir[1], 16); memcpy(frame.lamp2_color, lights->scenery_color[1], 16);
    }
    static const float none[4]; float lamps[2][4], points[2][4];
    memcpy(points, frame.point_color, sizeof points);
    memcpy(lamps[0], frame.lamp_color, 16); memcpy(lamps[1], frame.lamp2_color, 16);
    aim_highlight(share_count ? scene->eye_at : lights->eye_at, lights->scenery_shine_dir, frame.half_right, frame.half_up);
    bind_mesh(pass, b);
    int usual = (model->blend_from == 0 || model->blend_from == 5) && (model->blend_to == 0 || model->blend_to == 6) && !(model->opening[3] > 0);
    int solid = -1;
    for (int i = 0; i < model->mesh->sub_count; i++) {
        NativeSubMesh* sub = &model->mesh->subs[i];
        SceneMaterial* m = &model->materials[sub->material];
        if (m->hidden || sub->index_count == 0 || m->color[3] <= 0) continue;       /* the last: nothing of it would be seen */
        memcpy(frame.color, m->color, sizeof frame.color); memcpy(frame.slide, m->slide, sizeof frame.slide);
        for (int k = 0; k < 4; k++) frame.ambient[k] = (model->lights ? lights->ambient : lights->scenery_ambient)[k] * m->ambient[k];
        if (model->sky && model->lights == 0) memset(frame.ambient, 0, 12);
        frame.ambient[3] = m->full_at_255 ? baked * 128 / 255 : baked;
        if (m->unlit) memset(frame.ambient, 0, 12);
        if (m->unlit == 2) memset(frame.point_color, 0, sizeof frame.point_color); else memcpy(frame.point_color, points, sizeof points);
        memcpy(frame.lamp_color, m->unlit ? none : lamps[0], 16); memcpy(frame.lamp2_color, m->unlit ? none : lamps[1], 16);
        for (int k = 0; k < 3; k++) frame.shine[k] = m->shine[k] * m->shine_limit * lights->scenery_shine_color[k];
        frame.shine[3] = m->shine[0] > 0 ? m->shine[3] : 0;
        frame.second[0] = m->shadow_covers;
        frame.second[1] = model->cutoff; frame.second[2] = model->blend_from == 2; frame.second[3] = m->glare;
        int hides = usual && !m->full_at_255 && m->color[3] == 1 && b->full[i] && b->full_pictures[sub->material];
        if (hides != solid) SDL_BindGPUGraphicsPipeline(pass, scenery_pipeline(model, solid = hides));
        if (hdr) glare(pass, m->glare);
        SDL_PushGPUFragmentUniformData(c, 0, &frame, sizeof frame);
        SDL_GPUTextureSamplerBinding t[2] = {{pick(b->textures[sub->material]), sampler_for(m->sampling)},
                                             {pick(b->shadows[sub->material]), sampler_for(m->shadow_sampling)}};
        SDL_BindGPUFragmentSamplers(pass, 0, t, 2);
        for (int k = 0; k < (model->copy_count ? model->copy_count : 1); k++) {
            if (model->copy_count) memcpy(frame.world, model->copies[k], sizeof frame.world);
            SDL_PushGPUVertexUniformData(c, 0, &frame, sizeof frame);
            if (m->unlit != 1) { SDL_DrawGPUIndexedPrimitives(pass, sub->index_count, 1, sub->first_index, 0, 0); continue; }
            for (unsigned from = 0, at = 0; at <= sub->index_count; at += 3) {
                if (at < sub->index_count && ps2_draws(model->mesh, sub->first_index + at, frame.world, vp)) continue;
                if (at > from) SDL_DrawGPUIndexedPrimitives(pass, at - from, 1, sub->first_index + from, 0, 0);
                from = at + 3;
            }
        }
    }
}

/* ---- flat pictures ---- */

static SDL_GPUBuffer *sprite_vertices[ALL_LISTS], *sprite_indices;
static SDL_GPUTransferBuffer* sprite_upload[ALL_LISTS];
static int sprite_room[ALL_LISTS], sprite_index_room;

static SDL_GPUGraphicsPipeline* sprite_pipeline(int which, int from, int to) {
    static struct { int key; SDL_GPUGraphicsPipeline* pipeline; } made[64];
    static SDL_GPUShader *vertex, *fragments[3];
    static int count;
    int key = which | from << 3 | to << 7 | hdr << 11, on_top = which == 1;
    SDL_GPUGraphicsPipelineCreateInfo p = {0};
    SDL_GPUColorTargetDescription color = {0};
    SDL_GPUVertexBufferDescription buffer = {0, sizeof(SpriteVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    SDL_GPUVertexAttribute attributes[] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(SpriteVertex, pos)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(SpriteVertex, uv)},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(SpriteVertex, color)},
        {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(SpriteVertex, box)}};
    for (int i = 0; i < count; i++) if (made[i].key == key) return made[i].pipeline;
    if (count == 64) return made[0].pipeline;
    if (vertex == 0) {
        vertex = shader("sprite_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
        fragments[0] = shader("sprite_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
        fragments[1] = shader("sprite_glow_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
        fragments[2] = shader("sprite_full_glow_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
        if (!vertex || !fragments[0] || !fragments[1] || !fragments[2]) fail("sprite shaders");
    }
    p.vertex_shader = vertex; p.fragment_shader = fragments[hdr ? blend_kind(from, to) - MIXED : 0];
    p.vertex_input_state.vertex_buffer_descriptions = &buffer; p.vertex_input_state.num_vertex_buffers = 1;
    p.vertex_input_state.vertex_attributes = attributes; p.vertex_input_state.num_vertex_attributes = 4;
    p.multisample_state.sample_count = on_top ? SDL_GPU_SAMPLECOUNT_1 : SDL_GPU_SAMPLECOUNT_4;
    p.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    p.depth_stencil_state.enable_depth_test = which == 0;
    p.rasterizer_state.enable_depth_clip = !on_top;
    color.format = FINE;
    set_blend(&color.blend_state, from, to);
    p.target_info.color_target_descriptions = &color; p.target_info.num_color_targets = 1;
    p.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT; p.target_info.has_depth_stencil_target = !on_top;
    made[count].key = key;
    made[count].pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &p);
    if (made[count].pipeline == 0) fail("sprite pipeline");
    return made[count++].pipeline;
}

static void inset(float at[2], float by[2]);

/* Before any drawing: this frame's corners, and pictures not seen before. */
static void send_sprites(SDL_GPUCommandBuffer* c, int which) {
    SpriteList* l = sprites(which);
    Uint32 size = l->quad_count * 4 * sizeof *l->corners;
    if (l->quad_count == 0) return;
    for (int i = 0; i < l->batch_count; i++) {
        SpriteBatch* b = &l->batches[i];
        cut_out = (which == 1 || which == 4) && b->blend_from == 5;
        pick(shared_texture(b->pixels, b->width, b->height, b->sampling));
    }
    cut_out = 0;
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
    SpriteVertex* to_card = SDL_MapGPUTransferBuffer(gpu, sprite_upload[which], true);
    float at[2], by[2];
    memcpy(to_card, l->corners, size);
    inset(at, by);
    if (which && which < SPRITE_LISTS && (by[0] < 1 || by[1] < 1)) for (int i = 0; i < l->quad_count * 4; i += 4) for (int k = 0; k < 2; k++) {
        const SpriteVertex* v = &l->corners[i];
        float least = fminf(fminf(v[0].pos[k], v[1].pos[k]), v[2].pos[k]), most = fmaxf(fmaxf(v[0].pos[k], v[1].pos[k]), v[2].pos[k]);
        int large = most - least > 0.3f;         /* part of a background: that still goes to the edge */
        if (most <= 0 || least >= 1) continue;    /* parked out of sight, and stays there */
        for (int j = 0; j < 4; j++) {
            float p = v[j].pos[k];
            if (!large) {       /* what would hang over the old edge stays cut off there */
                float edge = p < 0 ? 0 : p > 1 ? 1 : p;
                for (int o = 0; o < 4 && edge != p; o++) if (fabsf(v[o].pos[1 - k] - v[j].pos[1 - k]) < 0.0005f && v[o].pos[k] != p) {
                    float part = (edge - p) / (v[o].pos[k] - p);
                    for (int t = 0; t < 2; t++) to_card[i + j].uv[t] += (v[o].uv[t] - v[j].uv[t]) * part;
                    p = edge;
                }
            }
            if (!large || (p > 0.02f && p < 0.98f)) to_card[i + j].pos[k] = at[k] + p * by[k];
            else if (large) to_card[i + j].pos[k] = p < 0.5f ? fminf(p, 0) : fmaxf(p, 1);
        }
    }
    SDL_UnmapGPUTransferBuffer(gpu, sprite_upload[which]);
    SDL_GPUTransferBufferLocation from = {sprite_upload[which], 0};
    SDL_GPUBufferRegion to = {sprite_vertices[which], 0, size};
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(c);
    SDL_UploadToGPUBuffer(pass, &from, &to, true);
    SDL_EndGPUCopyPass(pass);
}

static void draw_sprites(SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, int which, const float vp[4][4]) {       /* which: SHARED_LISTS and on are drawn as 0 */
    SpriteList* l = sprites(which);
    SDL_GPUBufferBinding vb = {sprite_vertices[which], 0}, ib = {sprite_indices, 0};
    if (l->quad_count == 0) return;
    for (int i = 0; i < l->batch_count; i++) {
        SpriteBatch* b = &l->batches[i];
        SDL_GPUTextureSamplerBinding t = {pick(shared_texture(b->pixels, b->width, b->height, b->sampling)), sampler_for(b->sampling)};
        SDL_BindGPUGraphicsPipeline(pass, sprite_pipeline(which < SPRITE_LISTS ? which : 0, b->blend_from, b->blend_to));
        if (i == 0) { SDL_BindGPUVertexBuffers(pass, 0, &vb, 1); SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT); }
        if (hdr) glare(pass, 0);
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

/* Menus are made for one shape: they stand in the middle of a wider window. Online, both players see the same picture whatever their
   windows are (exact), so there can also be bars above and below. */
static float narrow; static int narrow_exact;
void renderer_narrow(float widest, int exact) { narrow = widest; narrow_exact = exact; }
static float shape_width(void) { return narrow && width > height * narrow ? height * narrow : width; }
static float shape_height(void) { return narrow && narrow_exact && height > width / narrow * 1.005f ? width / narrow : height; }
static void middle(SDL_GPURenderPass* pass) {
    float wide = shape_width(), high = shape_height();
    int side = (int)((width - wide) / 2), above = (int)((height - high) / 2);
    SDL_SetGPUViewport(pass, &(SDL_GPUViewport){side, above, wide, high, 0, 1});
    SDL_SetGPUScissor(pass, &(SDL_Rect){side, above, (int)wide, (int)high});
}
float renderer_shape(void) { return shape_width() / shape_height(); }
/* Bars, words and menus are placed once, when their screen begins. If the window gets another shape later, the scene fills it at once, and
   what lies flat on it goes a little smaller into the middle until the next screen, except for what reaches an edge. */
static void inset(float at[2], float by[2]) {
    float now = renderer_shape(), then = screen_laid_for();
    by[0] = now > then * 1.005f ? then / now : 1; by[1] = now < then / 1.005f ? now / then : 1;
    at[0] = (1 - by[0]) / 2; at[1] = (1 - by[1]) / 2;
}

/* The picture takes the window's shape, from 4:3 on: as fine as it was asked to be, and more of it at the sides or in height. */
void renderer_resize(float shape) {
    int w = asked_w, h = asked_h;
    shape = SDL_max(shape, 4 / 3.0f);
    if (shape * h > w * 1.002f) w = (int)(shape * h / 2 + 0.5f) * 2; else if (shape * h < w * 0.998f) h = (int)(w / shape / 2 + 0.5f) * 2;
    if (w == width && h == height) return;
    SDL_WaitForGPUIdle(gpu);
    width = w; height = h;
    SDL_ReleaseGPUTexture(gpu, depth);
    if (marks_target) SDL_ReleaseGPUTexture(gpu, marks_target);
    if (marks) SDL_ReleaseGPUTexture(gpu, marks);
    marks_target = marks = 0;
    depth = surface(SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, 4);
    if (!depth || !start_picture()) { fail("render surfaces"); exit(1); }
}
/* Before each picture. While somebody drags the window's edge, the old picture is shown in it, as large as fits. */
void renderer_follow_window(void) {
    static int last_w, last_h, still = 6;       /* the first time at once */
    int w, h;
    if (!window || !SDL_GetWindowSizeInPixels(window, &w, &h) || w <= 0 || h <= 0) return;
    if (w != last_w || h != last_h) { if (last_w) still = 0; last_w = w; last_h = h; }
    if (still <= 6 && still++ == 6) renderer_resize((float)w / h);
}
void renderer_point(float* x, float* y) {
    int w = width, h = height;
    if (window) SDL_GetWindowSizeInPixels(window, &w, &h);
    float k = SDL_min((float)w / width, (float)h / height);
    *x = ((*x * w - w / 2.0f) / k) / shape_width() + 0.5f;
    *y = ((*y * h - h / 2.0f) / k) / shape_height() + 0.5f;
    float at[2], by[2];
    inset(at, by);
    if (*x > 0 && *x < 1) *x = (*x - at[0]) / by[0];
    if (*y > 0 && *y < 1) *y = (*y - at[1]) / by[1];
}

/* What stands in the scene, as one eye sees it. The game's order: by priority, and see-through parts from far to near. */
static void draw_view(SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SceneModel** models, int count, SceneLights* lights, const float vp[4][4], int particles, SceneModel** casters, int shadows, int marked_ground) {
    static Sorted* sorted;
    static int room;
    int n = 0, laid = 0;
    scene = lights;
    static SceneModel turned[64]; int turns = 0;
    float yaw = particles ? atan2f(lights->eye_at[0], lights->eye_at[2]) - atan2f(shared[0].eye_at[0], shared[0].eye_at[2]) : 0;
    if (count > room) sorted = realloc(sorted, (room = count) * sizeof *sorted);
    for (int i = 0; i < count; i++) {
        SceneModel* m = models[i];
        float d = 0;
        if (m->hidden || m->flat_shadow) continue;
        if (m->faces && particles && turns < 64) {        /* it was turned to the first player */
            SceneModel* t = &turned[turns++]; *t = *m; m = t;
            for (int k = 0; k < 3; k++) { float x = m->world[k][0], z = m->world[k][2]; m->world[k][0] = x * cosf(yaw) + z * sinf(yaw); m->world[k][2] = z * cosf(yaw) - x * sinf(yaw); }
        }
        if (m->order == 0x12) {     /* see-through: clip w is the distance along the camera's view */
            d = vp[3][3] + m->depth_bias;
            for (int k = 0; k < 3; k++) d += vp[k][3] * m->world[3][k];
        }
        sorted[n++] = (Sorted){m, d, i};
    }
    qsort(sorted, n, sizeof *sorted, by_order);
    int marked = -1, left = 0, sprites_drawn = 0;
    for (int i = 0; i <= n; i++) {
        /* A fighter's marked pieces go after the see-through scenery behind them: they fill in the depth too, and would keep it from being drawn. */
        if (i == n || (sorted[i].model->order >= 0x12 && !sorted[i].model->sky)) {
            if (marked < 0) for (int k = marked = left = 0; k < i; k++) if (!sorted[k].model->scenery && sorted[k].model->order < 0x12) {
                sorted[k].depth = vp[3][3];
                for (int j = 0; j < 3; j++) sorted[k].depth += vp[j][3] * sorted[k].model->world[3][j];
                marked = k + 1; left++;
            }
            marked_turn = 1;
            while (left > 0) {      /* the farthest first */
                int far = -1;
                for (int k = 0; k < marked; k++) if (!sorted[k].model->scenery && sorted[k].model->order < 0x12 && sorted[k].at >= 0 && (far < 0 || sorted[k].depth > sorted[far].depth)) far = k;
                if (far < 0 || (i < n && sorted[i].model->order == 0x12 && sorted[i].depth > sorted[far].depth)) break;
                draw_fighter(c, pass, sorted[far].model, sorted[far].model->lights ? sorted[far].model->lights : lights, vp);
                sorted[far].at = -1; left--;
            }
            marked_turn = 0;
        }
        if (i == n) break;
        if (sorted[i].model->order > SHADOW_ORDER && !sorted[i].model->sky) while (laid < shadows) { draw_shadow(c, pass, casters[laid], lights, shadow_maps[laid], vp); laid++; }
        if (marked_ground && sorted[i].model->order > SHADOW_ORDER && !sorted[i].model->sky) { lay_marks(c, pass, lights->eye_from, vp); marked_ground = 0; }
        if (sorted[i].model->over_sprites && !sprites_drawn) { draw_sprites(c, pass, particles, vp); sprites_drawn = 1; }
        (sorted[i].model->scenery ? draw_scenery : draw_fighter)(c, pass, sorted[i].model, sorted[i].model->lights ? sorted[i].model->lights : lights, vp);
    }
    if (!sprites_drawn) draw_sprites(c, pass, particles, vp);
}

static void draw_scene(SDL_GPUCommandBuffer* c, SceneModel** models, int count, SceneLights* lights, const float vp[4][4]) {
    static const float flat[4][4] = {{2, 0, 0, 0}, {0, -2, 0, 0}, {0, 0, 1, 0}, {-1, 1, 0, 1}};
    SDL_GPUColorTargetInfo color = {0};
    SDL_GPUDepthStencilTargetInfo z = {0};
    scene = lights;
    for (int i = 0; i < count; i++) if (models[i]->mesh->gpu == 0) models[i]->mesh->gpu = upload(models[i]); else {
        follow_pictures(models[i]);
        if (models[i]->mesh->moved) resend(models[i]->mesh->gpu, models[i]->mesh);
    }
    for (int i = 0; i < count; i++) models[i]->mesh->moved = 0;

    for (int i = 0; i < SPRITE_LISTS + (share_count > 1 ? share_count - 1 : 0); i++) send_sprites(c, i);
    SceneModel* casters[STAGE_FIGHTERS];
    int shadows = 0;
    if (lights->shadow_strength > 0 && fabsf(lights->shadow_axes[2][1]) > 0.05f)
        for (int i = 0; i < count && shadows < STAGE_FIGHTERS; i++) if (models[i]->casts_shadow && !models[i]->hidden) {
            draw_outline(c, models[i], lights, shadow_maps[shadows]);
            casters[shadows++] = models[i];
        }

    int marked_ground = draw_marks(c, models, count, vp);
    color = (SDL_GPUColorTargetInfo){0};
    color.texture = target; color.resolve_texture = resolved;
    color.load_op = SDL_GPU_LOADOP_CLEAR; color.store_op = SDL_GPU_STOREOP_RESOLVE;
    color.clear_color = (SDL_FColor){lights->back[0], lights->back[1], lights->back[2], hdr ? 0 : 1};
    z.texture = depth; z.clear_depth = 1; z.load_op = SDL_GPU_LOADOP_CLEAR; z.store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &color, 1, &z);
    middle(pass);
    int over = boards_in_front();
    draw_sprites(c, pass, 2, flat);
    for (int i = 3; i <= 4 && !over; i++) draw_sprites(c, pass, i, flat);
    if (share_count == 0) draw_view(c, pass, models, count, lights, vp, 0, casters, shadows, marked_ground);
    for (int i = 0; i < share_count; i++) {
        const Share* s = &shared[i]; SceneLights seen = *lights; memcpy(seen.eye_at, s->eye_at, sizeof seen.eye_at); memcpy(seen.eye_from, s->eye_from, sizeof seen.eye_from);
        int x = (int)(s->x * width + 0.5f), y = (int)(s->y * height + 0.5f), w = (int)((s->x + s->w) * width + 0.5f) - x, h = (int)((s->y + s->h) * height + 0.5f) - y;
        SDL_SetGPUViewport(pass, &(SDL_GPUViewport){x, y, w, h, 0, 1}); SDL_SetGPUScissor(pass, &(SDL_Rect){x, y, w, h});
        draw_view(c, pass, models, count, &seen, s->view_projection, i ? SHARED_LISTS + i - 1 : 0, casters, shadows, 0);
    }
    scene = lights;
    if (share_count) middle(pass);
    for (int i = 3; i <= 4 && over; i++) draw_sprites(c, pass, i, flat);
    SDL_EndGPURenderPass(pass);
    if (sprites(1)->quad_count) {
        color = (SDL_GPUColorTargetInfo){0};
        color.texture = resolved; color.load_op = SDL_GPU_LOADOP_LOAD; color.store_op = SDL_GPU_STOREOP_STORE;
        pass = SDL_BeginGPURenderPass(c, &color, 1, 0);
        middle(pass);
        draw_sprites(c, pass, 1, flat);
        SDL_EndGPURenderPass(pass);
    }
    send_loaded();      /* before the scene itself goes */
}

/* The PS2 game shows every picture, health bars and all, a little flatter and lighter: x 122/128 + 14. It keeps 5 bits per
   colour, and dropping the rest makes every shade about 4 darker than that, black 3. */
static float level[4] = {122 / 128.0f, 11 / 255.0f, 1 / 255.0f, 0};
void renderer_deep_blacks(int on) { level[0] = on ? 1 : 122 / 128.0f; level[1] = on ? 0 : 11 / 255.0f; level[2] = on ? 0 : 1 / 255.0f; }
/* The CRT look at full strength: how much more light the middle shades give and how much stronger colours are, as in a recording
   of João's television, and how much of the light of bright places spreads. */
static float tube[4] = {6, 1.5f, 0.5f, 0};
void renderer_crt(float strength) { if (getenv("MKD_TUBE")) sscanf(getenv("MKD_TUBE"), "%f,%f,%f", &tube[0], &tube[1], &tube[2]); tube[3] = strength; level[3] = strength * tube[2]; }

#ifdef SDL_PLATFORM_TVOS
enum { ASK_ROOM = 1 };
static const float SCREEN_POWER = 2.4f;     /* a television without HDR darkens dark shades as a tube did; a computer's screen a little less */
#else
enum { ASK_ROOM = 0 };
static const float SCREEN_POWER = 2.2f;
#endif
/* HDR: how strong the light brighter than white is, 0 for none. It is there only while the screen has room for it. */
static float hdr_strength, screen_room = 1;
static int film_on;
static float square;
void renderer_hdr(float strength) { hdr_strength = strength; }
void renderer_hdr_square(float level) { square = level; }
int renderer_bright(void) { return hdr; }
int renderer_knows_room(void) { return !ASK_ROOM && !getenv("MKD_ASK_ROOM"); }
static void follow_screen(void) {
    static float asked = -1;
    if (asked < 0) asked = getenv("MKD_ROOM") ? atof(getenv("MKD_ROOM")) : 0;      /* for tests without such a screen */
    int now = asked > 1 && !window && hdr_strength > 0;
    if (window && hdr_strength > 0) {
#ifdef SDL_PLATFORM_TVOS
        extern int tv_has_hdr(void);        /* topshelf.m; how bright the television gets, only the player can say */
        screen_room = tv_has_hdr() ? hdr_room() : 1;
#else
        screen_room = SDL_GetFloatProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1);
#endif
        now = screen_room > 1 && SDL_WindowSupportsGPUSwapchainComposition(gpu, window, SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR);
    }
    if (asked > 1) screen_room = asked;
    static float told;
    if (hdr_strength > 0 && screen_room != told && getenv("MKD_ROOM_TOLD")) fprintf(stderr, "room above white: %.2f of %.2f\n", told = screen_room, window ? SDL_GetFloatProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1) : 1);
    now = now && SDL_GPUTextureSupportsFormat(gpu, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    if (now == hdr) return;
    SDL_WaitForGPUIdle(gpu);
    if (window && !SDL_SetGPUSwapchainParameters(gpu, window, now ? SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR : SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC)) { fail("HDR"); hdr_strength = 0; return; }
    hdr = now;
    if (!start_picture()) exit(1);
}

/* What a television's tube spreads around bright places: the picture as light, a quarter as large and in ever smaller copies,
   and from those the glow, at that size too. */
static SDL_GPUTexture* tube_glow(SDL_GPUCommandBuffer* c, SDL_GPUSampler* edge, const float how[16]) {
    static SDL_GPUTexture* small[2]; static SDL_GPUGraphicsPipeline* pipelines[2]; static int w, h;
    static const char* const names[2] = {"spread_fragment", "around_fragment"};
    if (small[0] == 0 || w != SDL_max(width / 4, 1) || h != SDL_max(height / 4, 1)) {
        w = SDL_max(width / 4, 1); h = SDL_max(height / 4, 1);
        for (int i = 0; i < 2; i++) {
            SDL_GPUTextureCreateInfo info = {0};
            if (small[i]) SDL_ReleaseGPUTexture(gpu, small[i]);
            info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT; info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.width = w; info.height = h; info.layer_count_or_depth = 1; info.num_levels = 1;
            while (i == 0 && info.num_levels < 8 && SDL_min(w, h) >> info.num_levels) info.num_levels++;
            small[i] = SDL_CreateGPUTexture(gpu, &info);
        }
    }
    for (int i = 0; i < 2; i++) {
        if (pipelines[i] == 0) {
            SDL_GPUGraphicsPipelineCreateInfo p = {0};
            SDL_GPUColorTargetDescription color = {SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT};
            p.vertex_shader = shader("soft_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
            p.fragment_shader = shader(names[i], SDL_GPU_SHADERSTAGE_FRAGMENT, i == 0, 1);
            p.target_info.color_target_descriptions = &color; p.target_info.num_color_targets = 1;
            pipelines[i] = SDL_CreateGPUGraphicsPipeline(gpu, &p);
            SDL_ReleaseGPUShader(gpu, p.vertex_shader); SDL_ReleaseGPUShader(gpu, p.fragment_shader);
        }
        if (small[i] == 0 || pipelines[i] == 0) { fail("the glow around bright places"); return 0; }
        SDL_GPUColorTargetInfo to = {0};
        SDL_GPUTextureSamplerBinding t = {i ? small[0] : resolved, edge};
        to.texture = small[i]; to.load_op = SDL_GPU_LOADOP_DONT_CARE; to.store_op = SDL_GPU_STOREOP_STORE; to.cycle = true;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &to, 1, 0);
        SDL_BindGPUGraphicsPipeline(pass, pipelines[i]);
        SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
        if (i == 0) SDL_PushGPUFragmentUniformData(c, 0, how, 16 * sizeof *how);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
        if (i == 0) SDL_GenerateMipmapsForGPUTexture(c, small[0]);
    }
    return small[1];
}

/* Puts the picture on a screen or into a file, as large as fits. */
static void finish(SDL_GPUCommandBuffer* c, SDL_GPUTexture* to, SDL_GPUTextureFormat format, Uint32 w, Uint32 h, int bright) {
    static SDL_GPUGraphicsPipeline* made[4];
    static SDL_GPUTextureFormat made_for[4];
    static SDL_GPUSampler* edge;
    int which = 2 * bright + !(made_for[2 * bright] == format || made[2 * bright] == 0);
    if (made[which] == 0 || made_for[which] != format) {
        SDL_GPUGraphicsPipelineCreateInfo p = {0};
        SDL_GPUColorTargetDescription color = {format};
        SDL_GPUSamplerCreateInfo s = {0};
        p.vertex_shader = shader("soft_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
        p.fragment_shader = shader(bright ? "bright_fragment" : "finish_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
        p.target_info.color_target_descriptions = &color; p.target_info.num_color_targets = 1;
        made[which] = SDL_CreateGPUGraphicsPipeline(gpu, &p); made_for[which] = format;
        SDL_ReleaseGPUShader(gpu, p.vertex_shader); SDL_ReleaseGPUShader(gpu, p.fragment_shader);
        s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR; s.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR; s.max_lod = 16;
        s.address_mode_u = s.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        if (edge == 0) edge = SDL_CreateGPUSampler(gpu, &s);
        if (made[which] == 0) { fail("the last step"); return; }
    }
    SDL_GPUColorTargetInfo target_info = {0};
    float k = SDL_min((float)w / width, (float)h / height);
    SDL_GPUViewport view = {(w - width * k) / 2, (h - height * k) / 2, width * k, height * k, 0, 1};
    if (view.w > w * 0.995f && view.h > h * 0.995f) { view.x = view.y = 0; view.w = w; view.h = h; }      /* no line at an edge from rounding */
    float how[16] = {level[0], level[1], level[2], level[3], film_on || !bright ? 0 : hdr_strength, screen_room, window ? SDL_GetFloatProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1) : 1, bright && format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        view.x + view.w * 0.5f, view.y + view.h * 0.48f, view.h * 0.15f, square, tube[0], tube[1], bright ? 0 : SCREEN_POWER, tube[3]};
    SDL_GPUTexture* glow = tube[3] > 0 ? tube_glow(c, edge, how) : 0;
    if (glow == 0) how[3] = how[15] = 0;
    SDL_GPUTextureSamplerBinding t[2] = {{resolved, edge}, {glow ? glow : resolved, edge}};
    target_info.texture = to; target_info.load_op = SDL_GPU_LOADOP_CLEAR; target_info.store_op = SDL_GPU_STOREOP_STORE;
    target_info.clear_color.a = 1;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &target_info, 1, 0);
    SDL_SetGPUViewport(pass, &view);
    SDL_BindGPUGraphicsPipeline(pass, made[which]);
    SDL_BindGPUFragmentSamplers(pass, 0, t, 2);
    SDL_PushGPUFragmentUniformData(c, 0, how, sizeof how);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

/* A video fills the picture, as far as its own shape allows. */
static int draw_film(SDL_GPUCommandBuffer* c) {
    static SDL_GPUTexture* film;
    static int film_w, film_h, shown;
    int w, h, turn;
    const unsigned char* pixels = film_picture(&w, &h, &turn);
    if (pixels == 0) return 0;
    if (film == 0 || w != film_w || h != film_h) { if (film) SDL_ReleaseGPUTexture(gpu, film); film = make_texture(pixels, film_w = w, film_h = h); }
    else if (turn != shown) fill_texture(film, pixels, w, h, 1);
    shown = turn;
    send_loaded();
    SDL_GPUBlitInfo b = {0};
    float shape = film_shape(), across = SDL_min(width, height * shape), down = across / shape;
    b.source.texture = film; b.source.w = w; b.source.h = h;
    b.destination.texture = resolved; b.destination.x = (Uint32)((width - across) / 2); b.destination.y = (Uint32)((height - down) / 2); b.destination.w = (Uint32)across; b.destination.h = (Uint32)down;
    b.load_op = SDL_GPU_LOADOP_CLEAR; b.clear_color.a = 1; b.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(c, &b);
    return 1;
}

/* Some words in the lower left corner for a moment, whatever the game is showing. */
static SDL_GPUTexture* notice;
static int notice_w, notice_h;
static Uint64 notice_until;
void renderer_say(const char* words) {
    SDL_Surface* s = SDL_CreateSurface((int)strlen(words) * 8 + 8, 16, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* r = s ? SDL_CreateSoftwareRenderer(s) : 0;
    if (r == 0) { if (s) SDL_DestroySurface(s); return; }
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255); SDL_RenderClear(r);
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255); SDL_RenderDebugText(r, 4, 4, words); SDL_RenderPresent(r);
    for (int i = 0; i < s->w * s->h; i++) ((unsigned char*)s->pixels)[i * 4 + 3] = 0;       /* it is no light, see shaders.glsl */
    if (notice) SDL_ReleaseGPUTexture(gpu, notice);
    notice = empty_texture(notice_w = s->w, notice_h = s->h, 1); send_pixels(notice, s->pixels, s->w, s->h, 0);
    notice_until = SDL_GetTicks() + 1500;
    SDL_DestroyRenderer(r); SDL_DestroySurface(s);
}
static void draw_notice(SDL_GPUCommandBuffer* c) {
    SDL_GPUBlitInfo b = {0};
    int times = SDL_max(height / 360, 1);
    if (notice == 0 || SDL_GetTicks() > notice_until || notice_w * times + 32 * times > width) return;
    send_loaded();
    b.source.texture = notice; b.source.w = notice_w; b.source.h = notice_h;
    b.destination.texture = resolved; b.destination.x = 16 * times; b.destination.y = height - (16 + notice_h) * times; b.destination.w = notice_w * times; b.destination.h = notice_h * times;
    b.load_op = SDL_GPU_LOADOP_LOAD; b.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(c, &b);
}

/* The buttons for playing on an iPhone's or iPad's screen. They are no part of the game's picture: they lie over it as sharp as the
   screen is, at the same size whatever the picture does. */
#ifdef MKD_PHONE
#include "touch.h"
static void draw_signs(SDL_GPUCommandBuffer* c, SDL_GPUTexture* to, SDL_GPUTextureFormat format, Uint32 w, Uint32 h) {
    enum { MOST = 24 };
    static SDL_GPUGraphicsPipeline* made; static SDL_GPUTextureFormat made_for;
    static SDL_GPUTexture* picture; static SDL_GPUSampler* smooth; static float drawn_for;
    TouchSign s[MOST];
    float all[3 * MOST][4] = {{0}}, dots = SDL_GetWindowPixelDensity(window);
    int across, down, n = touch_signs(s, MOST);
    if (n == 0 || !SDL_GetWindowSize(window, &across, &down) || across <= 0 || down <= 0) return;
    if (picture == 0 || drawn_for != dots) {
        int pw, ph;
        unsigned char* pixels = touch_picture(drawn_for = dots, &pw, &ph);
        if (pixels == 0) return;
        if (picture) SDL_ReleaseGPUTexture(gpu, picture);
        picture = empty_texture(pw, ph, 1); send_pixels(picture, pixels, pw, ph, 0);
        send_loaded(); free(pixels);
    }
    if (made == 0 || made_for != format) {
        SDL_GPUGraphicsPipelineCreateInfo p = {0};
        SDL_GPUColorTargetDescription color = {format};
        SDL_GPUSamplerCreateInfo how = {0};
        color.blend_state.enable_blend = true;
        color.blend_state.src_color_blendfactor = color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color.blend_state.dst_color_blendfactor = color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        p.vertex_shader = shader("touch_vertex", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
        p.fragment_shader = shader("touch_fragment", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
        p.target_info.color_target_descriptions = &color; p.target_info.num_color_targets = 1;
        if (made) SDL_ReleaseGPUGraphicsPipeline(gpu, made);
        made = SDL_CreateGPUGraphicsPipeline(gpu, &p); made_for = format;
        SDL_ReleaseGPUShader(gpu, p.vertex_shader); SDL_ReleaseGPUShader(gpu, p.fragment_shader);
        how.min_filter = how.mag_filter = SDL_GPU_FILTER_LINEAR;
        how.address_mode_u = how.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        if (smooth == 0) smooth = SDL_CreateGPUSampler(gpu, &how);
        if (made == 0) { fail("the buttons to touch"); return; }
    }
    for (int i = 0; i < n; i++) {
        float place[4] = {s[i].x / across, s[i].y / down, s[i].w / across, s[i].h / down};
        memcpy(all[i], place, 16); memcpy(all[MOST + i], s[i].part, 16); all[2 * MOST + i][0] = s[i].strength;
    }
    SDL_GPUColorTargetInfo target_info = {0};
    SDL_GPUTextureSamplerBinding t = {picture, smooth};
    target_info.texture = to; target_info.load_op = SDL_GPU_LOADOP_LOAD; target_info.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &target_info, 1, 0);
    SDL_SetGPUViewport(pass, &(SDL_GPUViewport){0, 0, w, h, 0, 1});
    SDL_BindGPUGraphicsPipeline(pass, made);
    SDL_PushGPUVertexUniformData(c, 0, all, sizeof all);
    SDL_BindGPUFragmentSamplers(pass, 0, &t, 1);
    SDL_DrawGPUPrimitives(pass, 6 * n, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}
#else
#define draw_signs(c, to, format, w, h)
#endif

void renderer_draw(SceneModel** models, int count, SceneLights* lights, const float vp[4][4]) {
    extern int display_off;
    follow_screen();
    SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(gpu);
    SceneLights dark;
    if (display_off) {
        dark = *lights; memset(dark.back, 0, sizeof dark.back); lights = &dark;
        count = 0; for (int i = 0; i < 3; i++) sprites_clear(i);
    }
    if (!(film_on = draw_film(c))) draw_scene(c, models, count, lights, vp);
    draw_notice(c);
    if (window) {
        SDL_GPUTexture* screen = 0; Uint32 w, h;
        SDL_WindowFlags f = SDL_GetWindowFlags(window);
        bool unseen = !(f & SDL_WINDOW_HIDDEN) && (f & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED));      /* the system might make us wait long for a picture nobody sees; the game goes on, as a controller still plays it */
        if (!unseen && SDL_WaitAndAcquireGPUSwapchainTexture(c, window, &screen, &w, &h) && screen) {
            finish(c, screen, SDL_GetGPUSwapchainTextureFormat(gpu, window), w, h, hdr);
            draw_signs(c, screen, SDL_GetGPUSwapchainTextureFormat(gpu, window), w, h);
        } else SDL_DelayNS(8000000);        /* no screen to wait for */
    }
    SDL_SubmitGPUCommandBuffer(c);
}

/* Average time from handing over a frame to the GPU finishing it. */
double renderer_gpu_ms(int frames, SceneModel** models, int count, SceneLights* lights, const float vp[4][4]) {
    Uint64 total = 0;
    follow_screen();
    SDL_GPUTexture* shown = surface(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, 1);
    for (int i = 0; i < frames + 20; i++) {
        SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(gpu);
        Uint64 t = SDL_GetTicksNS();
        draw_scene(c, models, count, lights, vp);
        finish(c, shown, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, width, height, hdr);
        SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(c);
        SDL_WaitForGPUFences(gpu, true, &f, 1);
        SDL_ReleaseGPUFence(gpu, f);
        if (i >= 20) total += SDL_GetTicksNS() - t;    /* skip warm-up */
    }
    SDL_ReleaseGPUTexture(gpu, shown);
    return total / 1e6 / frames;
}

int renderer_save(const char* path) {
    SDL_GPUTransferBufferCreateInfo t = {SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, width * height * 4, 0};
    SDL_GPUTransferBuffer* down = SDL_CreateGPUTransferBuffer(gpu, &t);
    SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUTexture* finished = surface(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, 1);
    finish(c, finished, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, width, height, hdr && getenv("MKD_BRIGHT") != 0);      /* or, for tests, all the light with the brightest as white */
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
void renderer_stop(void) { send_loaded(); SDL_WaitForGPUIdle(gpu); if (staging) SDL_ReleaseGPUTransferBuffer(gpu, staging); SDL_DestroyGPUDevice(gpu); if (window) SDL_DestroyWindow(window); SDL_Quit(); }
