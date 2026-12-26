/* Particles: stands where the GameCube drawing file (gc_render.c) was, turning each live particle into a quad in the
   scene, or on the picture for the few that are flat. */
#include "libmkparticle/fields.h"
#include "libmkparticle/geometry.h"
#include "libmkparticle/particle.h"
#include "libmkparticle/streams.h"
#include "libmkparticle/texture_anim.h"
#include "math/gxVect.h"
#include "platform/display.h"
#include "platform/display_metrics.h"
#include "rw/rwcamera_internal.h"
#include "rw/rwengine.h"
#include "runtime/cam.h"
#include "runtime/mk_particle.h"
#include "runtime/mk_render.h"
#include "assets.h"
#include "scene.h"
#include <math.h>
#include <string.h>

extern RwCamera* Camera;
extern int puzzle_side(void);
extern const unsigned char* motorfx_dye(const PfxVm* vm);       /* what a red effect of Motor Kombat's is to be instead */
extern void might_draw(void), stage_draw(void);
extern void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]);

static PfxVec3 plus(PfxVec3 a, PfxVec3 b, float k) { return (PfxVec3){a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }

static PfxVec3 placed(const float m[4][4], PfxVec3 p) {
    return (PfxVec3){p.x * m[0][0] + p.y * m[1][0] + p.z * m[2][0] + m[3][0], p.x * m[0][1] + p.y * m[1][1] + p.z * m[2][1] + m[3][1],
                     p.x * m[0][2] + p.y * m[1][2] + p.z * m[2][2] + m[3][2]};
}

static int bright(float c) { return c > 255 ? 255 : c < 0 ? 0 : (int)c; }

void particle_render(PfxVm* vm) {
    static const PfxColor white = {255, 255, 255, 255};
    const float (*m)[4] = (const float (*)[4])vm->transforms[vm->particles.active_transform].matrix.elements;
    int count = vm->transforms[vm->particles.active_transform].live, flat = vm->flag150_02;
    int step = pfx_get_struct_size(vm, 0x100), age_step = pfx_get_struct_size(vm, 0x301);
    const char *place = pfx_get_field(vm, -2, 0x100), *age = pfx_get_field(vm, -2, 0x301);
    const char* scale = vm->render_flags & 0x20 ? pfx_get_field(vm, -2, 0x102) : 0;
    const char* angle = vm->render_flags & 0x40 ? pfx_get_field(vm, -2, 0x103) : 0;
    const char* color = vm->render_flags & 0x10 ? pfx_get_field(vm, -2, 0x101) : 0;
    const char* frame = vm->texture_anim.frame_count && vm->render_flags & 0x100 ? pfx_get_field(vm, -2, 0x104) : 0;
    PfxVec3 up, side, light = {0};
    int ermac = renderer_bright() && !vm->flag150_02 && vm->render_texture && !strcmp(vm->render_texture->name, "EYE");
    int red = vm->render_texture && !strcmp(vm->render_texture->mask, RED_LIGHTNING);
    const unsigned char* dye = motorfx_dye(vm);
    if (place == 0) return;
    pfx_get_billboard_vector(vm, &up, &side);
    if (!flat) {
        up = (PfxVec3){up.x * 2, up.y * 2, up.z * 2};
        side = vm->flag150_10 ? (PfxVec3){side.x * 2, side.y * 2, side.z * 2} : (PfxVec3){side.x * -2, side.y * -2, side.z * -2};
    }
    if (vm->flag150_08) light = placed(m, *(PfxVec3*)&vm->light_position);
    for (int i = 0; i < count; i++) {
        PfxVec3 a = up, s = side, p = *(const PfxVec3*)(place + i * step), at[4];
        const PfxColor* c = color ? (const PfxColor*)(color + i * step) : vm->flag150_80 ? &vm->color1B4 : &white;
        float u = 0, v = 0, wide = 1, high = 1;
        PfxColor turned = *c;
        if (red && c->b > c->r) { turned.r = c->b; turned.b = c->r; c = &turned; }
        if (dye) { turned.r = c->r * dye[0] / 255; turned.g = c->r * dye[1] / 255; turned.b = c->r * dye[2] / 255; c = &turned; }
        SpriteVertex q[4];
        if (vm->texture_anim.frame_count) {
            const PfxTextureFrame* f = frame ? (const PfxTextureFrame*)(frame + i * step)
                : &vm->texture_anim.frames[age ? pfx_texture_getframe(&vm->texture_anim, *(const float*)(age + i * age_step)) : 0];
            u = f->u; v = f->v; wide = vm->texture_anim.u_step; high = vm->texture_anim.v_step;
        }
        if (angle) {
            float sine = sinf(-*(const float*)(angle + i * step)), cosine = cosf(-*(const float*)(angle + i * step));
            s = (PfxVec3){side.x * cosine - up.x * sine, side.y * cosine - up.y * sine, side.z * cosine - up.z * sine};
            a = (PfxVec3){side.x * sine + up.x * cosine, side.y * sine + up.y * cosine, side.z * sine + up.z * cosine};
        }
        if (scale) {
            float k = *(const float*)(scale + i * step);
            s = (PfxVec3){s.x * k, s.y * k, s.z * k}; a = (PfxVec3){a.x * k, a.y * k, a.z * k};
        }
        if (flat && !angle) p = plus(plus(p, s, -1), a, 1);     /* the flat axes are not doubled, but the corner is as if they were */
        else p = plus(plus(p, s, -0.5f), a, 0.5f);
        if (flat) { p.y = 480 - p.y; p.x += s.x; p.y += 2 * a.y; p.z = 0; }
        at[0] = p; at[1] = plus(p, a, -1); at[2] = plus(at[1], s, 1); at[3] = plus(p, s, 1);
        for (int k = 0; k < 4; k++) {
            PfxVec3 w = flat ? (PfxVec3){(at[k].x + puzzle_side()) / screen_width, at[k].y / screen_height, 0} : placed(m, at[k]);
            q[k].pos[0] = w.x; q[k].pos[1] = w.y; q[k].pos[2] = w.z;
            q[k].uv[0] = k < 2 ? u : u + wide; q[k].uv[1] = k == 0 || k == 3 ? v : v + high;
            q[k].color[0] = c->r; q[k].color[1] = c->g; q[k].color[2] = c->b; q[k].color[3] = c->a;
            if (vm->flag150_08) {       /* a lamp near the particles adds to their own colour */
                float x = w.x - light.x, y = w.y - light.y, z = w.z - light.z, d = sqrtf(x * x + y * y + z * z);
                float fall = vm->light_attenuation[0] + vm->light_attenuation[1] * d + vm->light_attenuation[2] * d * d;
                float near = fall > 0.0001f ? 1 / fall : 10000;
                q[k].color[0] = bright(c->r + near * vm->light_color.r); q[k].color[1] = bright(c->g + near * vm->light_color.g);
                q[k].color[2] = bright(c->b + near * vm->light_color.b); q[k].color[3] = bright(c->a + near * vm->light_color.a);
            }
        }
        sprite_add(flat ? 4 : 0, vm->render_texture, 5, vm->render_blend_mode == 1 ? 2 : 6, q);
        if (ermac) sprite_add(0, vm->render_texture, 5, 2, q);        /* HDR: the green spark that the game has on each of his eyes, once more as light */
    }
}

/* The particle code writes each tick into memory of its own, so that the last one can still be drawn. */
void particles_tick(void) {
    mkpfx_set_environment();
    mkpfx_camera_begin();
    streampool_nextframe();
}

void particles_gather(void) {
    int shares = motor_shares();
    rwEngineRecord()->unk00 = (void*)Camera;
    for (int i = shares ? shares - 1 : 0; i >= 0; i--) {        /* Motor Kombat's players each see them turned to themselves */
        if (shares) { extern RwMatrix* camera_mat; motor_look_from(i); fight_look(); arena_faces(&camera_mat->at.x); mkpfx_camera_begin(); }
        sprites_share(i); sprites_clear(0);
        insert_PFXlist_in_transl_tree();
        render_transl_atomics();
    }
    might_draw(); stage_draw();
}
