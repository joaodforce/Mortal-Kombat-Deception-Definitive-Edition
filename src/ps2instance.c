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

RpGeometry* inplaceGeometryNativeRead(RWbastreamUnk02* stream, RpGeometry* geometry) {
    struct Mesh { unsigned short* indices; unsigned int count; RpMaterial* material; }* meshes =
        (void*)(geometry->meshHeader + 1);
    NativeMesh* mesh = calloc(1, sizeof *mesh);
    RWbaresourUnk03* entry;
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
    entry = rwEngineRecord()->unk134.unk00.unk00(sizeof *entry + sizeof mesh, 0x3050d);
    memset(entry, 0, sizeof *entry);
    *(NativeMesh**)(entry + 1) = mesh;
    entry->unk0C = geometry;
    entry->unk08 = sizeof mesh;
    entry->unk10 = &geometry->repEntry;
    entry->unk14 = discard;
    geometry->repEntry = entry;
    return geometry;
}

NativeMesh* native_mesh(RpGeometry* geometry) { return *(NativeMesh**)(geometry->repEntry + 1); }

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
