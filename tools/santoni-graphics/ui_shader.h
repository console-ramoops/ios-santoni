#ifndef SANTONI_GRAPHICS_UI_SHADER_H
#define SANTONI_GRAPHICS_UI_SHADER_H
#include <stdint.h>
#define SGFX_UI_SHADER_BYTES (1024u*1024u)
#define SGFX_UI_SHADER_NAME 64u
#define SGFX_UI_RECT_SAMPLERS 8u
/* Copy exact GL source extents, normalizing rectangle samplers (including
 * vec3/vec4 projected coordinates) and Apple ES half-float literals (1.h).
 * No framebuffer-fetch or blur approximation is manufactured. Caller frees. */
char *sgfx_ui_shader_source(int32_t,const char *const *,const int32_t *,char [SGFX_UI_SHADER_NAME]);
char *sgfx_ui_shader_source_multi(int32_t,const char *const *,const int32_t *,
    char [SGFX_UI_RECT_SAMPLERS][SGFX_UI_SHADER_NAME],unsigned *);
#endif
