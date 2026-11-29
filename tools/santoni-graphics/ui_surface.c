#include "ui_surface.h"
#include <stdlib.h>
#include <string.h>
static bool format_supported(uint32_t fmt)
{
    return fmt==SGFX_UI_BGRA || fmt==SGFX_UI_WRAPPED ||
        fmt==SGFX_UI_B3A8 || fmt==SGFX_UI_W30R ||
        fmt==SGFX_UI_A008 || fmt==SGFX_UI_LA08 || fmt==SGFX_UI_RGHA;
}
static size_t format_bpe(uint32_t fmt)
{
    if(fmt==SGFX_UI_A008)return 1u;
    if(fmt==SGFX_UI_LA08)return 2u;
    if(fmt==SGFX_UI_RGHA)return 8u;
    return 4u;
}
bool sgfx_ui_surface_valid(const struct sgfx_ui_surface *s,size_t *packed_bytes)
{
    if(!s || !packed_bytes || !s->base || !s->width || !s->height ||
        !format_supported(s->format) || s->width>4096 || s->height>4096)return false;
    size_t bpe=format_bpe(s->format);
    size_t row_bytes=(size_t)s->width*bpe;
    if(s->stride<row_bytes || s->offset>s->allocation_bytes ||
        s->height>SGFX_UI_MAX_BYTES/s->stride)return false;
    if(bpe>=4u && (s->stride&3u))return false;
    if(!sgfx_ui_plane_fits(s->offset,s->stride,row_bytes,s->height,s->allocation_bytes) ||
        (uintptr_t)s->base>UINTPTR_MAX-s->allocation_bytes)return false;
    if(s->format==SGFX_UI_B3A8) {
        if(!s->alpha_base || s->alpha_stride<s->width ||
            !sgfx_ui_plane_fits(s->alpha_offset,s->alpha_stride,s->width,s->height,s->alpha_allocation_bytes) ||
            (uintptr_t)s->alpha_base>UINTPTR_MAX-s->alpha_allocation_bytes)return false;
        uintptr_t rgb_start=(uintptr_t)s->base+s->offset;
        uintptr_t rgb_end=rgb_start+(size_t)s->stride*(s->height-1u)+row_bytes;
        uintptr_t a_start=(uintptr_t)s->alpha_base+s->alpha_offset;
        uintptr_t a_end=a_start+(size_t)s->alpha_stride*(s->height-1u)+s->width;
        if(rgb_start<a_end && a_start<rgb_end)return false;
    }
    *packed_bytes=(size_t)s->width*s->height*4u;return true;
}
static bool transfer_ops(const struct sgfx_ui_transfer_ops *ops,bool read)
{
    return ops && ops->fence_status && (read?ops->finish && ops->read_rgba:ops->upload_rgba!=NULL);
}
static bool completed_fence(const struct sgfx_ui_transfer_ops *ops,uint32_t *sequence)
{
    uint32_t submitted=0,completed=0;
    if(!ops->fence_status(ops->context,&submitted,&completed) || submitted!=completed)return false;
    *sequence=submitted;return true;
}
static void decode_row_to_rgba(const struct sgfx_ui_surface *s,unsigned row,uint8_t *dest)
{
    const uint8_t *source=s->base+s->offset+(size_t)row*s->stride;
    if(s->format==SGFX_UI_B3A8 || s->format==SGFX_UI_W30R) {
        const uint8_t *alpha=s->format==SGFX_UI_B3A8?
            (s->alpha_base+s->alpha_offset+(size_t)row*s->alpha_stride):NULL;
        for(unsigned x=0;x<s->width;x++,dest+=4) {
            uint32_t word=0;
            memcpy(&word,source+(size_t)x*4u,sizeof(word));
            sgfx_ui_b3a8_unpack(word,alpha?alpha[x]:0xffu,dest);
        }
    } else if(s->format==SGFX_UI_A008) {
        for(unsigned x=0;x<s->width;x++,source++,dest+=4) {
            dest[0]=0;dest[1]=0;dest[2]=0;dest[3]=source[0];
        }
    } else if(s->format==SGFX_UI_LA08) {
        for(unsigned x=0;x<s->width;x++,source+=2,dest+=4) {
            dest[0]=source[0];dest[1]=source[0];dest[2]=source[0];dest[3]=source[1];
        }
    } else if(s->format==SGFX_UI_RGHA) {
        for(unsigned x=0;x<s->width;x++,source+=8,dest+=4) {
            uint16_t h[4];memcpy(h,source,sizeof(h));
            dest[0]=sgfx_ui_f16_to_u8(h[0]);dest[1]=sgfx_ui_f16_to_u8(h[1]);
            dest[2]=sgfx_ui_f16_to_u8(h[2]);dest[3]=sgfx_ui_f16_to_u8(h[3]);
        }
    } else if(s->format==SGFX_UI_WRAPPED && s->alpha_first) {
        for(unsigned x=0;x<s->width;x++,source+=4,dest+=4) {
            dest[0]=source[3];dest[1]=source[2];dest[2]=source[1];dest[3]=source[0];
        }
    } else {
        for(unsigned x=0;x<s->width;x++,source+=4,dest+=4) {
            dest[0]=source[2];dest[1]=source[1];dest[2]=source[0];dest[3]=source[3];
        }
    }
}
static void encode_row_from_rgba(const struct sgfx_ui_surface *s,unsigned row,const uint8_t *source)
{
    uint8_t *dest=s->base+s->offset+(size_t)row*s->stride;
    if(s->format==SGFX_UI_B3A8 || s->format==SGFX_UI_W30R) {
        uint8_t *alpha=s->format==SGFX_UI_B3A8?
            (s->alpha_base+s->alpha_offset+(size_t)row*s->alpha_stride):NULL;
        for(unsigned x=0;x<s->width;x++,source+=4) {
            uint32_t word=sgfx_ui_b3a8_pack(source);
            memcpy(dest+(size_t)x*4u,&word,sizeof(word));
            if(alpha)alpha[x]=source[3];
        }
    } else if(s->format==SGFX_UI_A008) {
        for(unsigned x=0;x<s->width;x++,source+=4,dest++)dest[0]=source[3];
    } else if(s->format==SGFX_UI_LA08) {
        for(unsigned x=0;x<s->width;x++,source+=4,dest+=2) {dest[0]=source[0];dest[1]=source[3];}
    } else if(s->format==SGFX_UI_RGHA) {
        for(unsigned x=0;x<s->width;x++,source+=4,dest+=8) {
            uint16_t h[4]={sgfx_ui_u8_to_f16(source[0]),sgfx_ui_u8_to_f16(source[1]),
                sgfx_ui_u8_to_f16(source[2]),sgfx_ui_u8_to_f16(source[3])};
            memcpy(dest,h,sizeof(h));
        }
    } else if(s->format==SGFX_UI_WRAPPED && s->alpha_first) {
        for(unsigned x=0;x<s->width;x++,source+=4,dest+=4) {
            dest[0]=source[3];dest[1]=source[2];dest[2]=source[1];dest[3]=source[0];
        }
    } else {
        for(unsigned x=0;x<s->width;x++,source+=4,dest+=4) {
            dest[0]=source[2];dest[1]=source[1];dest[2]=source[0];dest[3]=source[3];
        }
    }
}
bool sgfx_ui_upload(const struct sgfx_ui_transfer_ops *ops,const struct sgfx_ui_surface *surface)
{
    size_t size=0;
    if(!transfer_ops(ops,false) || !sgfx_ui_surface_valid(surface,&size))return false;
    struct sgfx_ui_surface s=*surface;uint32_t sequence;
    if(!completed_fence(ops,&sequence))return false;
    uint8_t *pixels=malloc(size);if(!pixels)return false;
    for(unsigned y=0;y<s.height;y++) {
        unsigned row=s.flip_y?s.height-1u-y:y;
        decode_row_to_rgba(&s,row,pixels+(size_t)y*s.width*4u);
    }
    bool ok=ops->upload_rgba(ops->context,s.width,s.height,pixels);
    free(pixels);return ok;
}
bool sgfx_ui_commit(const struct sgfx_ui_transfer_ops *ops,const struct sgfx_ui_surface *surface,uint32_t *sequence)
{
    size_t size=0;
    if(!sequence || !transfer_ops(ops,true) || !sgfx_ui_surface_valid(surface,&size))return false;
    struct sgfx_ui_surface s=*surface;uint32_t before=0,prior_completed=0,finished=0,after=0;
    if(!ops->fence_status(ops->context,&before,&prior_completed) || prior_completed>before ||
        !ops->finish(ops->context) ||
        !completed_fence(ops,&finished) || finished<before)return false;
    uint8_t *pixels=malloc(size);if(!pixels)return false;
    bool ok=ops->read_rgba(ops->context,s.width,s.height,pixels) &&
        completed_fence(ops,&after) && after>=finished && after!=0;
    if(ok) {
        for(unsigned y=0;y<s.height;y++) {
            unsigned row=s.flip_y?s.height-1u-y:y;
            encode_row_from_rgba(&s,row,pixels+(size_t)y*s.width*4u);
        }
        *sequence=after;
    }
    free(pixels);return ok;
}
