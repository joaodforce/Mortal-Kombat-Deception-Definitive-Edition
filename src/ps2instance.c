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
    free(mesh->vertices); free(mesh->indices); free(mesh->subs); free(mesh);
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

RpGeometry* inplaceGeometryNativeRead(RWbastreamUnk02* stream, RpGeometry* geometry) {
    struct Mesh { unsigned short* indices; unsigned int count; RpMaterial* material; }* meshes =
        (void*)(geometry->meshHeader + 1);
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
    }
    mesh->indices = calloc(g->numTriangles * 3, sizeof *mesh->indices);
    mesh->subs = calloc(g->matList.numMaterials, sizeof *mesh->subs);
    for (int m = 0; m < g->matList.numMaterials; m++) {
        NativeSubMesh* sub = &mesh->subs[mesh->sub_count++];
        sub->first_index = mesh->index_count; sub->material = m;
        for (int i = 0; i < g->numTriangles; i++) if (g->triangles[i].matIndex == m) for (int k = 0; k < 3; k++) mesh->indices[mesh->index_count++] = g->triangles[i].vertIndex[k];
        sub->index_count = mesh->index_count - sub->first_index;
    }
    return mesh;
}

NativeMesh* native_mesh(RpGeometry* geometry) {
    if (geometry->repEntry == 0) keep_mesh(geometry, plain_mesh(geometry));
    return *(NativeMesh**)(geometry->repEntry + 1);
}

RWbastreamUnk02* inplaceSkinGeometryNativeRead(RWbastreamUnk02* stream, RpGeometry* geometry) {
    unsigned int head[5], bytes;   /* the PS2 exporter writes a meaningless size here */
    RpSkin* skin;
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
    if (RwStreamRead(stream, magic, 8) != 8 || magic[0] != 0x00325350) return 0;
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
