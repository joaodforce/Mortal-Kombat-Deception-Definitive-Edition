/* PS2 counterparts of the game's in-place readers (gcinstance.c). */
#include "platform/gcinstance.h"
#include "runtime/cstring.h"
#include "gameware/baresour.h"
#include "gameware/baerr.h"
#include "rw/rpskin.h"
#include "rw/rwengine.h"
#include "rw/rwstream.h"
#include "rw/batextur.h"
#include "runtime/instance.h"
#include "runtime/mk_plugins.h"
#include "native.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned char* here(RWbastreamUnk02* s) { return s->unk0C.span.unk08 + s->unk0C.span.unk00; }

static void discard(RWbaresourUnk03* entry) {
    NativeMesh* mesh = *(NativeMesh**)(entry + 1);
    free(mesh->vertices); free(mesh->rest); free(mesh->indices); free(mesh->subs); free(mesh);
}

static RWbaresourUnk03* keep_mesh(RpGeometry* geometry, NativeMesh* mesh) {
    RWbaresourUnk03* entry = rwEngineRecord()->unk134.unk00.unk00(sizeof *entry + sizeof mesh, 0x3050d);
    memset(entry, 0, sizeof *entry);
    *(NativeMesh**)(entry + 1) = mesh;
    entry->unk0C = geometry;
    entry->unk08 = sizeof mesh;
    entry->unk10 = &geometry->repEntry;
    entry->unk14 = discard;
    return geometry->repEntry = entry;
}

/* ---- the GameCube's models ---- */

const unsigned char* native_file_start;
static unsigned int big(const unsigned char* p) { return (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned int to_32(RWbastreamUnk02* s) { return -(unsigned int)(here(s) - native_file_start) & 31; }
static int from_gamecube(RWbastreamUnk02* s) {     /* a data chunk that starts with the console's number, 6 */
    const unsigned int* w = (const unsigned int*)here(s);
    return w[0] == 1 && w[2] >> 16 == 0x1803 | w[2] == 0x1803FFFF && w[3] == 6;
}
static unsigned int* places; static RpGeometry* placed;     /* of the last model read, for its skin */

static RpGeometry* read_gc_geometry(RWbastreamUnk02* stream, RpGeometry* geometry) {
    struct Mesh { unsigned short* indices; unsigned int count; RpMaterial* material; }* meshes = (void*)(geometry->meshHeader + 1);
    unsigned int head[6], pad; unsigned char* start; int lists = geometry->meshHeader->numMeshes, materials[256], good;
    NativeMesh* mesh = calloc(1, sizeof *mesh);
    if (RwStreamRead(stream, head, 24) != 24 || lists > 256) return 0;
    start = here(stream); RwStreamSkip(stream, head[4]); pad = to_32(stream);
    for (int i = 0; i < lists; i++) for (int m = 0; m < geometry->matList.numMaterials; m++) if (geometry->matList.materials[m] == meshes[i].material) { materials[i] = m; break; }
    free(places); places = 0;
    good = gc_decode_mesh(mesh, start, head[4], here(stream) + pad, head[5] - pad, materials, lists, &places);
    if (!good) { fprintf(stderr, "a GameCube model is in a layout that is not understood: %d lists, %u + %u bytes, columns", lists, head[4], head[5]);
        for (unsigned int i = 0; i < big(start + 8) && i < 8; i++) fprintf(stderr, " %d/%d/%d@%u", start[16 + 8 * i], start[17 + 8 * i], start[18 + 8 * i], big(start + 12 + 8 * i)); fprintf(stderr, "\n"); return 0; }
    RwStreamSkip(stream, head[5]);
    placed = geometry;
    keep_mesh(geometry, mesh);
    return geometry;
}

static RWbastreamUnk02* read_gc_skin(RWbastreamUnk02* stream, RpGeometry* geometry) {
    unsigned int head[5], bytes, n = geometry->numVertices, most;
    RpSkin* skin;
    if (RwStreamRead(stream, head, 20) != 20) return 0;
    skin = rwEngineRecord()->unk134.unk10(_rpSkinGlobals.skinFreeList, 0x30116);
    memset(skin, 0, sizeof *skin);
    skin->numBones = head[4] & 0xFF; skin->numUsedBones = head[4] >> 8 & 0xFF; skin->maxNumWeights = most = head[4] >> 16 & 0xFF;
    bytes = skin->numBones * sizeof(RwMatrix);
    skin->platformWeights = rwEngineRecord()->unk134.unk00.unk00(bytes + skin->numUsedBones, 0x30116);
    skin->skinToBoneMatrices = skin->platformWeights;
    skin->usedBoneList = (unsigned char*)skin->platformWeights + bytes;
    if (RwStreamRead(stream, skin->usedBoneList, skin->numUsedBones) != skin->numUsedBones) return 0;
    if (most > 1) {     /* for each vertex its bones, then their shares in 128ths */
        const unsigned char *bones = here(stream), *shares = bones + most * n;
        NativeMesh* mesh = geometry->repEntry ? *(NativeMesh**)(geometry->repEntry + 1) : 0;
        if (mesh && placed == geometry) for (unsigned int i = 0; i < mesh->vertex_count; i++) {
            NativeVertex* v = &mesh->vertices[i]; unsigned int at = places[i] * most, sum = 0;
            if (places[i] >= n) return 0;
            for (unsigned int c = 0; c < 3; c++) {
                v->bone[c] = c < most ? bones[at + c] : 0; v->weight[c] = 0;
                if (c < most) sum += shares[at + c];
            }
            for (unsigned int c = 0; c < 3 && c < most && sum; c++) v->weight[c] = shares[at + c] / (float)sum;
        }
        RwStreamSkip(stream, most * n * 2);
    } else {
        NativeMesh* mesh = geometry->repEntry ? *(NativeMesh**)(geometry->repEntry + 1) : 0;
        if (mesh && placed == geometry) for (unsigned int i = 0; i < mesh->vertex_count; i++) {
            int b = mesh->vertices[i].bone[0];
            mesh->vertices[i].bone[0] = b < skin->numUsedBones ? skin->usedBoneList[b] : 0;
        }
    }
    if (RwStreamRead(stream, skin->skinToBoneMatrices, bytes) != bytes) return 0;
    for (unsigned int i = 0; i < bytes; i += 4) *(unsigned int*)((char*)skin->skinToBoneMatrices + i) = big((unsigned char*)skin->skinToBoneMatrices + i);
    RpSkinGeometrySetSkin(geometry, skin);
    return stream;
}

static int read_gc_texture(RWbastreamUnk02* stream, RwTexture** texture) {     /* the console's number has been read */
    unsigned char head[84], r[20]; const unsigned char *image, *palette; unsigned char* pixels;
    if (RwStreamRead(stream, head, 84) != 84 || RwStreamRead(stream, r, 20) != 20) return 0;
    int w = r[4] << 8 | r[5], h = r[6] << 8 | r[7], depth = r[8], kind = r[10];
    unsigned int size = big(r + 16), pad = to_32(stream);
    image = here(stream) + pad; size -= pad; palette = image + size;     /* the first of its sizes; the smaller ones follow */
    pixels = gc_decode_texture(image, size, w, h, kind, palette, r[11]);
    if (pixels == 0) { fprintf(stderr, "a GameCube picture %dx%d of kind %d is not understood\n", w, h, kind); return 0; }
    RwRaster* raster = RwRasterCreate(w, h, 32, 0x504 | 0x80);
    raster->unk04 = pixels; raster->unk18 = w * 4;
    *texture = RwTextureCreate(raster);
    (*texture)->filter_flags = big(head);
    return 1;
}

RpGeometry* inplaceGeometryNativeRead(RWbastreamUnk02* stream, RpGeometry* geometry) {
    struct Mesh { unsigned short* indices; unsigned int count; RpMaterial* material; }* meshes =
        (void*)(geometry->meshHeader + 1);
    if (from_gamecube(stream)) return read_gc_geometry(stream, geometry);
    NativeMesh* mesh = calloc(1, sizeof *mesh);
    for (int i = 0; i < geometry->meshHeader->numMeshes; i++) {
        unsigned int head[2]; int m;
        if (RwStreamRead(stream, head, 8) != 8) return 0;
        for (m = 0; m < geometry->matList.numMaterials; m++)
            if (geometry->matList.materials[m] == meshes[i].material) break;
        MkmaterialExtra* table = MK_MATERIAL_PLUGIN(meshes[i].material)->extra;
        if (!ps2_decode_mesh(mesh, m, table ? table->data : 0, table ? table->count : 0, here(stream), head[0])) {
            if (getenv("MKD_BADPART")) { FILE* f = fopen(getenv("MKD_BADPART"), "wb"); fwrite(here(stream), 1, head[0], f); fclose(f); }
            fprintf(stderr, "model part %d (%u bytes) is in a layout that is not understood\n", i, head[0]);
            return 0;
        }
        RwStreamSkip(stream, head[0]);
    }
    if (getenv("MKD_NORMALS")) for (int k = 0; k < mesh->sub_count; k++) {
        int none = 0; RpMaterial* m = geometry->matList.materials[mesh->subs[k].material];
        for (unsigned int i = 0; i < mesh->subs[k].index_count; i++) { const float* n = mesh->vertices[mesh->indices[mesh->subs[k].first_index + i]].normal; none += n[0] == 0 && n[1] == 0 && n[2] == 0; }
        if (none) printf("%s: %d of %u corners have no normal\n", m->texture ? m->texture->name : "-", none, mesh->subs[k].index_count);
    }
    keep_mesh(geometry, mesh);
    return geometry;
}

/* A few models on the disc are plain lists of corners and triangles instead of packets for the PS2's drawing chip. */
static NativeMesh* plain_mesh(RpGeometry* g) {
    NativeMesh* mesh = calloc(1, sizeof *mesh);
    const float *place = g->morphTarget->verts, *normal = g->morphTarget->normals;
    const unsigned char* color = g->preLitLum;
    const RpSkin* skin = RpSkinGeometryGetSkin(g);
    mesh->plain = 1;
    mesh->vertex_count = g->numVertices;
    mesh->vertices = calloc(g->numVertices, sizeof *mesh->vertices);
    for (int i = 0; i < g->numVertices; i++) {
        NativeVertex* v = &mesh->vertices[i];
        memcpy(v->pos, place + i * 3, 12);
        if (normal) memcpy(v->normal, normal + i * 3, 12);
        if (g->texCoords[0]) memcpy(v->uv, (float*)g->texCoords[0] + i * 2, 8);
        memcpy(v->uv2, g->texCoords[1] ? (float*)g->texCoords[1] + i * 2 : v->uv, 8);
        for (int c = 0; c < 4; c++) v->color[c] = color ? (color[i * 4 + c] + 1) / 2 : c == 3 ? 128 : 0;     /* 128 is full in packets */
        v->weight[0] = 1;
        if (skin && skin->vertexBoneIndices) for (int k = 0; k < 3; k++) { v->bone[k] = skin->vertexBoneIndices[i] >> 8 * k & 0xFF; v->weight[k] = skin->vertexBoneWeights[i].values[k]; }      /* the shaders' three */
        if (skin && skin->vertexBoneIndices) v->bone[3] = skin->vertexBoneIndices[i] >> 24;      /* its share is what the others leave; only Deadly Alliance's painted models have one, see pose_painted */
    }
    mesh->indices = calloc(g->numTriangles * 3, sizeof *mesh->indices);
    mesh->subs = calloc(g->matList.numMaterials, sizeof *mesh->subs);
    const struct Mesh { unsigned short* indices; unsigned int count; RpMaterial* material; }* parts = g->meshHeader && g->meshHeader->numMeshes == g->matList.numMaterials ? (void*)(g->meshHeader + 1) : 0;
    for (int i = 0; i < g->matList.numMaterials; i++) {     /* in the order the header gives: trees with soft edges come after the hill behind them */
        int m = i;
        if (parts) for (int k = 0; k < g->matList.numMaterials; k++) if (g->matList.materials[k] == parts[i].material) { m = k; break; }
        NativeSubMesh* sub = &mesh->subs[mesh->sub_count++];
        sub->first_index = mesh->index_count; sub->material = m;
        for (int i = 0; i < g->numTriangles; i++) if (g->triangles[i].matIndex == m) for (int k = 0; k < 3; k++) mesh->indices[mesh->index_count++] = g->triangles[i].vertIndex[k];
        sub->index_count = mesh->index_count - sub->first_index;
    }
    return mesh;
}

/* Some of Deadly Alliance's scenery, such as banners and ghosts, goes from one shape to the next; the game's own code says how far it is. */
void pose_mesh(const RpAtomic* atomic) {
    const RpGeometry* g = atomic->geometry;
    const RpInterpolator* at = &atomic->interpolator;
    NativeMesh* mesh = g->numMorphTargets > 1 && g->repEntry ? *(NativeMesh**)(g->repEntry + 1) : 0;
    int from = at->startMorphTarget, to = at->endMorphTarget;
    if (mesh == 0 || !mesh->plain || from < 0 || to < 0 || from >= g->numMorphTargets || to >= g->numMorphTargets) return;
    if (mesh->shape[0] == from && mesh->shape[1] == to && mesh->between == at->position) return;
    const RpMorphTarget *a = &g->morphTarget[from], *b = &g->morphTarget[to];
    if (a->verts == 0 || b->verts == 0) return;
    for (unsigned int i = 0; i < mesh->vertex_count; i++) for (int k = 0; k < 3; k++) {
        const float *p = (const float*)a->verts + i * 3 + k, *q = (const float*)b->verts + i * 3 + k;
        mesh->vertices[i].pos[k] = *p + (*q - *p) * at->position;
        if (a->normals && b->normals) { p = (const float*)a->normals + i * 3 + k; q = (const float*)b->normals + i * 3 + k; mesh->vertices[i].normal[k] = *p + (*q - *p) * at->position; }
    }
    mesh->shape[0] = from; mesh->shape[1] = to; mesh->between = at->position; mesh->moved = 1;
}

NativeMesh* native_mesh(RpGeometry* geometry) {
    if (geometry->repEntry == 0) keep_mesh(geometry, plain_mesh(geometry));
    return *(NativeMesh**)(geometry->repEntry + 1);
}

RWbastreamUnk02* inplaceSkinGeometryNativeRead(RWbastreamUnk02* stream, RpGeometry* geometry) {
    unsigned int head[5], bytes;   /* the PS2 exporter writes a meaningless size here */
    RpSkin* skin;
    if (from_gamecube(stream)) return read_gc_skin(stream, geometry);
    if (RwStreamRead(stream, head, sizeof head) != sizeof head || head[0] != 1 || head[3] != 4) return 0;
    skin = rwEngineRecord()->unk134.unk10(_rpSkinGlobals.skinFreeList, 0x30116);
    memset(skin, 0, sizeof *skin);
    skin->numBones = head[4] & 0xFF;
    skin->numUsedBones = (head[4] >> 8) & 0xFF;
    skin->maxNumWeights = (head[4] >> 16) & 0xFF;
    bytes = skin->numBones * sizeof(RwMatrix);
    skin->platformWeights = rwEngineRecord()->unk134.unk00.unk00(bytes + skin->numUsedBones, 0x30116);
    skin->skinToBoneMatrices = skin->platformWeights;
    skin->usedBoneList = (unsigned char*)skin->platformWeights + bytes;
    if (RwStreamRead(stream, skin->usedBoneList, skin->numUsedBones) != skin->numUsedBones) return 0;
    if (RwStreamRead(stream, skin->skinToBoneMatrices, bytes) != bytes) return 0;
    RwStreamSkip(stream, 16);
    RpSkinGeometrySetSkin(geometry, skin);
    return stream;
}

int _inplaceNativeTextureRead(RWbastreamUnk02* stream, RwTexture** texture) {
    /* "PS2" + sampling flags, name, mask, then a header and the uploads */
    unsigned int length, version, magic[2], info[4], data_size;
    RwRaster* raster;
    char text[64];
    unsigned char* pixels;
    if (!RwStreamFindChunk(stream, 1, &length, &version)) return 0;
    if (RwStreamRead(stream, magic, 4) != 4) return 0;
    if (magic[0] == 0x06000000) return read_gc_texture(stream, texture);
    if (RwStreamRead(stream, magic + 1, 4) != 4 || magic[0] != 0x00325350) return 0;
    for (int i = 0; i < 2; i++) {
        if (!RwStreamFindChunk(stream, 2, &length, &version)) return 0;
        if (length > sizeof text) return 0;
        RwStreamRead(stream, text, length);
    }
    if (!RwStreamFindChunk(stream, 1, &length, &version)) return 0;
    if (!RwStreamFindChunk(stream, 1, &length, &version) || length != 64) return 0;
    RwStreamRead(stream, info, 16);
    RwStreamSkip(stream, length - 16);
    if (!RwStreamFindChunk(stream, 1, &data_size, &version)) return 0;
    /* the recorded length leaves out alignment padding, so use what the stream holds */
    data_size = stream->unk0C.span.unk04 - stream->unk0C.span.unk00;
    pixels = ps2_decode_texture(here(stream), data_size, info[0], info[1], info[2]);
    if (pixels == 0) {
        if (getenv("MKD_BADPART")) { FILE* f = fopen(getenv("MKD_BADPART"), "wb"); fwrite(here(stream), 1, data_size, f); fclose(f); }
        fprintf(stderr, "texture %ux%u, %u bit is in a layout that is not understood\n", info[0], info[1], info[2]);
        return 0;
    }
    RwStreamSkip(stream, data_size);
    raster = RwRasterCreate(info[0], info[1], 32, 0x504 | 0x80);
    raster->unk04 = pixels;
    raster->unk18 = info[0] * 4;
    *texture = RwTextureCreate(raster);
    (*texture)->filter_flags = magic[1];
    return 1;
}
