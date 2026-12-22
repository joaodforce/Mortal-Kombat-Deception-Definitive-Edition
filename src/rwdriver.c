/* RenderWare's device driver for this port. The engine asks for services
   through _rwDeviceGetHandle(); drawing itself lives in renderer.c. */
#include "gameware/badevice.h"
#include "gameware/baraster.h"
#include "gameware/bageomet.h"
#include "gameware/baclump.h"
#include "gameware/skingcn.h"
#include "gameware/imports.h"
#include <stdlib.h>

RWskingcnUnk00 _rpSkinGlobals;
extern int _rpDlLightPluginAttach(void);
extern int RpMatGCAlphaPassAttach(void);

static int fine(void* a, void* b, int c) { return 1; }

static int raster_create(void* out, void* object, int flags) {
    RWbarasterUnk00* r = object;
    r->unk18 = 0;
    r->unk20 = flags & 7;
    r->unk21 = flags & 0xF8;
    r->unk23 = (flags >> 8) & 0xFF;
    return 1;
}

static int raster_destroy(void* out, void* object, int flags) {
    RWbarasterUnk00* r = object;
    if (r->unk00 == r) free(r->unk04);
    r->unk04 = 0;
    return 1;
}

static int level_count(void* out, void* object, int flags) { *(int*)out = 1; return 1; }

static int driver_system(int request, void* out, void* inout, int in);
static int state(int which, void* value) { return 1; }
static RWbadeviceUnk07 driver = {1.0f, driver_system, 0.0f, 1.0f, state, state};

static int driver_system(int request, void* out, void* inout, int in) {
    RWCBDeviceTableEntry* table = out;
    int i;
    switch (request) {
    case 4: *(RWbadeviceUnk07*)out = driver; return 1;
    case 5: *(int*)out = 1; return 1;
    case 7: return in < 1;
    case 10: *(int*)out = 0; return 1;
    case 11:
        for (i = 0; i < in; i++) table[i] = fine;
        if (in > 4) table[4] = raster_create;
        if (in > 5) table[5] = raster_destroy;
        if (in > 0x1C) table[0x1C] = level_count;
        return 1;
    case 19: *(int*)out = 0x400; return 1;
    case 22: *(short*)out = 3; return 1;
    case 0: case 1: case 2: case 3: case 8: case 9: case 17: case 18: return 1;
    default: return 0;
    }
}

RWbadeviceUnk07* _rwDeviceGetHandle(void) { return &driver; }
int _rwDeviceRegisterPlugin(void) { return 1; }

/* The original pipelines fed GameCube display lists; ours are not needed. */
int _rxWorldDevicePluginAttach(void) { return RpMatGCAlphaPassAttach(); }
int _rpCreatePlatformMaterialPipelines(void) { return 1; }
int _rpCreatePlatformWorldSectorPipelines(void) { return 1; }
int _rpCreatePlatformAtomicPipelines(void) { return 1; }
void _rpDestroyPlatformMaterialPipelines(void) {}
void _rpDestroyPlatformWorldSectorPipelines(void) {}
void _rpDestroyPlatformAtomicPipelines(void) {}
int _rwIm3DCreatePlatformRenderPipelines(void* a) { return 1; }
int _rwIm3DCreatePlatformTransformPipeline(void* a) { return 1; }
void _rwIm3DDestroyPlatformRenderPipelines(void* a) {}
void _rwIm3DDestroyPlatformTransformPipeline(void* a) {}
int _rpMultiTexturePlatformPluginsAttach(void) { return 1; }
void* _rpMatFXPipelineAtomicSetup(void* atomic) { return atomic; }
void* _rpMatFXPipelineWorldSectorSetup(void* sector) { return sector; }

int _rpMatFXSetupDualRenderState(void* dual, int state) { return 1; }  /* the GameCube one is empty too */
int _rpMatFXPipelinesCreate(void) { return 1; }
int _rpMatFXPipelinesDestroy(void) { return 1; }
int _rpSkinPipelinesCreate(unsigned int types) { return 1; }
int _rpSkinPipelinesDestroy(void) { return 1; }
RWbaclumpUnk00* _rpSkinPipelinesAttach(RWbaclumpUnk00* atomic, int type) { return atomic; }
RWbageometUnk00* _rpSkinInitialize(RWbageometUnk00* geometry) { return geometry; }
RWbageometUnk00* _rpSkinDeinitialize(RWbageometUnk00* geometry) {
    RWrpskinUnk00* skin = RpSkinGeometryGetSkin(geometry);
    if (skin != 0 && skin->unk24 != 0) {
        ((RWbadeviceUnk05*)RwEngineInstance)->unk134.unk00.unk04(skin->unk24);
        skin->unk24 = 0;
    }
    return geometry;
}
int _rwpathisabsolute(const char* path) { return path[0] == '/' || (path[0] && path[1] == ':'); }

/* Work space for the highlight pictures; the game lends its loading screen. */
static unsigned char image_space[128 * 128 * 4];
unsigned char* ImagePixels = image_space;
