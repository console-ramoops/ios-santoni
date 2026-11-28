/* CPU IOSurface transfer around real Mesa rendering. No external surface is
 * mapped for GPU DMA: the GLES backend owns its separate texture/target BOs.
 * Supports BGRA, wrapped client surfaces (format 0, BGRA/ABGR), and Apple
 * 10-bit XR10 ('b3a8' 2-plane / 'w30r' 1-plane) ported from ios-sweet_k6a. */
#ifndef SANTONI_GRAPHICS_UI_SURFACE_H
#define SANTONI_GRAPHICS_UI_SURFACE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define SGFX_UI_WRAPPED 0u
#define SGFX_UI_BGRA 0x42475241u
#define SGFX_UI_B3A8 0x62336138u
#define SGFX_UI_W30R 0x77333072u
#define SGFX_UI_MAX_BYTES (16u*1024u*1024u)
struct sgfx_ui_surface {
    uint8_t *base;
    size_t allocation_bytes,offset;
    uint32_t width,height,stride,format;
    bool flip_y;
    bool alpha_first; /* wrapped client surface (format==0) in A,B,G,R byte order */
    uint8_t *alpha_base;
    size_t alpha_offset,alpha_allocation_bytes;
    uint32_t alpha_stride;
};
struct sgfx_ui_transfer_ops {
    void *context;
    /* upload must copy client bytes before returning (GLES client-memory
     * semantics, unpack PBO disabled). Client memory is never GPU-mapped. */
    bool (*upload_rgba)(void *,uint32_t,uint32_t,const uint8_t *);
    bool (*finish)(void *);
    /* readback is synchronous client memory, with pack PBO/row state reset. */
    bool (*read_rgba)(void *,uint32_t,uint32_t,uint8_t *);
    bool (*fence_status)(void *,uint32_t *,uint32_t *);
};
/* Apple BGR10_XR maps 8-bit SDR v to the exact XR code 384 + 2*v. */
static inline uint8_t sgfx_ui_xr10_to_u8(uint32_t value)
{
    if(value<=384u)return 0u;
    if(value>=894u)return 255u;
    return (uint8_t)((value-383u)>>1);
}
static inline uint32_t sgfx_ui_b3a8_pack(const uint8_t rgba[4])
{
    uint32_t r=384u+2u*(uint32_t)rgba[0];
    uint32_t g=384u+2u*(uint32_t)rgba[1];
    uint32_t b=384u+2u*(uint32_t)rgba[2];
    return b|(g<<10)|(r<<20);
}
static inline void sgfx_ui_b3a8_unpack(uint32_t rgb,uint8_t alpha,uint8_t rgba[4])
{
    rgba[0]=sgfx_ui_xr10_to_u8((rgb>>20)&1023u);
    rgba[1]=sgfx_ui_xr10_to_u8((rgb>>10)&1023u);
    rgba[2]=sgfx_ui_xr10_to_u8(rgb&1023u);
    rgba[3]=alpha;
}
static inline bool sgfx_ui_plane_fits(size_t offset,size_t stride,size_t row_bytes,
    size_t height,size_t length)
{
    return height!=0 && row_bytes!=0 && offset<=length &&
        stride>=row_bytes && row_bytes<=length-offset &&
        height-1u<=(length-offset-row_bytes)/stride;
}
bool sgfx_ui_surface_valid(const struct sgfx_ui_surface *,size_t *);
bool sgfx_ui_upload(const struct sgfx_ui_transfer_ops *,const struct sgfx_ui_surface *);
/* Destination bytes change only after finish, readback and the post-readback
 * fence agree. Successful completion is a transfer result, not hardware proof. */
bool sgfx_ui_commit(const struct sgfx_ui_transfer_ops *,const struct sgfx_ui_surface *,uint32_t *);
#endif
