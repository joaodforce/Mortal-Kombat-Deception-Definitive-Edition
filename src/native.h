#ifndef MKD_NATIVE_H
#define MKD_NATIVE_H
/* Shared by the native (Mac/Windows) layer. No game headers here. */

typedef struct NativeVertex {
    float pos[3];
    float normal[3];
    float uv[2], uv2[2];
    unsigned char color[4];
    unsigned char bone[4];
    float weight[3];
} NativeVertex;

typedef struct NativeSubMesh {
    unsigned int first_index, index_count;
    int material;               /* index in the geometry's material list */
} NativeSubMesh;

typedef struct NativeMesh {
    NativeVertex* vertices;
    unsigned int vertex_count;
    unsigned int* indices;
    unsigned int index_count;
    NativeSubMesh* subs;
    int sub_count;
    void* gpu;                  /* owned by the renderer */
} NativeMesh;

/* PS2 mesh decoder (ps2mesh.c). Returns 0 when the data is not understood. */
/* bones/bone_count: the material's own bone table; the packets index into it. */
int ps2_decode_mesh(NativeMesh* mesh, int material, const int* bones, int bone_count, const unsigned char* data, unsigned int size);

/* PS2 texture decoder (ps2texture.c): fills RGBA8, alpha 0x80 becomes 255. */
unsigned char* ps2_decode_texture(const unsigned char* data, unsigned int size, int width, int height, int depth);

#endif
