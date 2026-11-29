/* Rectangle normalization pattern: ios-sailfish/tools/sweetgl/eagl.c.
 * Unlike a substring rewrite, comments and source lengths do not supply
 * sampler metadata. Shader/raster admission remains the kernel's obligation. */
#include "ui_shader.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct token {size_t start,bytes;};
static bool letter(char ch)
{return (ch>='a' && ch<='z') || (ch>='A' && ch<='Z') || ch=='_';}
static bool digit(char ch) {return ch>='0' && ch<='9';}
static bool space(char ch) {return ch==' ' || ch=='\t' || ch=='\r' || ch=='\n';}
static bool next(const char *text,size_t bytes,size_t *position,struct token *out)
{
    size_t pos=*position;
    for(;;) {
        while(pos<bytes && space(text[pos]))pos++;
        if(pos+1<bytes && text[pos]=='/' && text[pos+1]=='/') {
            while(pos<bytes && text[pos]!='\n')pos++;continue;
        }
        if(pos+1<bytes && text[pos]=='/' && text[pos+1]=='*') {
            pos+=2;while(pos+1<bytes && !(text[pos]=='*' && text[pos+1]=='/'))pos++;
            if(pos>=bytes-1)return false;pos+=2;continue;
        }
        break;
    }
    if(pos==bytes) {*position=pos;out->bytes=0;return true;}
    size_t start=pos++;
    if(letter(text[start]))while(pos<bytes && (letter(text[pos]) || digit(text[pos])))pos++;
    *out=(struct token){start,pos-start};*position=pos;return true;
}
static void strip_half_suffix(char *text,size_t bytes)
{
    size_t i=0;
    while(i<bytes) {
        if(text[i]=='#' && (i==0 || text[i-1]=='\n')) {
            while(i<bytes && text[i]!='\n')i++;
            continue;
        }
        if(i+1<bytes && text[i]=='/' && text[i+1]=='/') {
            while(i<bytes && text[i]!='\n')i++;
            continue;
        }
        if(i+1<bytes && text[i]=='/' && text[i+1]=='*') {
            i+=2;while(i+1<bytes && !(text[i]=='*' && text[i+1]=='/'))i++;
            i+=2;continue;
        }
        if((digit(text[i]) || text[i]=='.') && (i==0 || (!letter(text[i-1]) && !digit(text[i-1])))) {
            size_t j=i;bool has_digit=false,has_dot=false;
            while(j<bytes && digit(text[j])) {has_digit=true;j++;}
            if(j<bytes && text[j]=='.') {has_dot=true;j++;while(j<bytes && digit(text[j])) {has_digit=true;j++;}}
            if(has_digit && has_dot && j<bytes && (text[j]=='h' || text[j]=='H') &&
                (j+1==bytes || (!letter(text[j+1]) && !digit(text[j+1])))) {
                text[j]=(text[j-1]=='.')?'0':' ';
            }
            i=j>i?j:i+1;continue;
        }
        i++;
    }
}
static bool equal(const char *text,struct token token,const char *word)
{return token.bytes==strlen(word) && !memcmp(text+token.start,word,token.bytes);}
char *sgfx_ui_shader_source_multi(int32_t count,const char *const *parts,const int32_t *length,
    char samplers[SGFX_UI_RECT_SAMPLERS][SGFX_UI_SHADER_NAME],unsigned *out_count)
{
    if(!samplers || !out_count)return NULL;
    memset(samplers,0,SGFX_UI_RECT_SAMPLERS*SGFX_UI_SHADER_NAME);
    *out_count=0;
    if(count<0 || count>64 || (count && !parts))return NULL;
    size_t sizes[64],bytes=0;
    for(int32_t i=0;i<count;i++) {
        if(!parts[i])return NULL;
        size_t n=0;
        if(length && length[i]>=0)n=(size_t)length[i];
        else {while(n<=SGFX_UI_SHADER_BYTES && parts[i][n])n++;}
        if(n>SGFX_UI_SHADER_BYTES-bytes || memchr(parts[i],0,n))return NULL;
        sizes[i]=n;bytes+=n;
    }
    char *source=malloc(bytes+1);if(!source)return NULL;
    size_t pos=0;for(int32_t i=0;i<count;i++) {memcpy(source+pos,parts[i],sizes[i]);pos+=sizes[i];}source[bytes]=0;
    strip_half_suffix(source,bytes);
    size_t at=0,scan=0;struct token token={0};bool modern=false;
    /* Insert after leading preprocessor lines, leaving #version first and
     * extension directives ahead of the new uniform declaration. */
    while(next(source,bytes,&scan,&token) && token.bytes) {
        if(!equal(source,token,"#"))break;
        struct token directive={0};if(!next(source,bytes,&scan,&directive))goto bad;
        if(equal(source,directive,"version")) {
            size_t number=scan;while(number<bytes && space(source[number]))number++;
            modern=number+3<=bytes && !memcmp(source+number,"300",3);
        }
        while(scan<bytes && source[scan]!='\n')scan++;
        if(scan<bytes)scan++;at=scan;
    }
    scan=0;unsigned n_rect=0;bool projected=false;
    while(next(source,bytes,&scan,&token) && token.bytes) {
        if(equal(source,token,"gl_LastFragData"))goto bad;
        if(equal(source,token,"texture2DRectProj"))projected=true;
        if(equal(source,token,"sampler2DRect")) {
            struct token name={0},terminator={0};
            if(!next(source,bytes,&scan,&name) || !name.bytes || !letter(source[name.start]) ||
                name.bytes>=SGFX_UI_SHADER_NAME || !next(source,bytes,&scan,&terminator) || !equal(source,terminator,";"))goto bad;
            unsigned found=n_rect;
            for(unsigned k=0;k<n_rect;k++) {
                if(strlen(samplers[k])==name.bytes && !memcmp(samplers[k],source+name.start,name.bytes)) {found=k;break;}
            }
            if(found==n_rect) {
                if(n_rect>=SGFX_UI_RECT_SAMPLERS)goto bad;
                memcpy(samplers[n_rect],source+name.start,name.bytes);
                samplers[n_rect][name.bytes]=0;
                n_rect++;
            }
        }
    }
    if(scan<bytes)goto bad; /* Unterminated comment, never partial metadata. */
    *out_count=n_rect;
    if(!n_rect)return source;
    if(strstr(source,"sgfx_rect_scale") || strstr(source,"sgfx_rect_project"))goto bad;
    char decls[1024];size_t decls_len=0;
    if(n_rect==1) {
        const char *prefix=modern?
            "#define sampler2DRect sampler2D\n#define texture2DRect(s,c) texture(s,(c)*sgfx_rect_scale)\nuniform highp vec2 sgfx_rect_scale;\n":
            "#define sampler2DRect sampler2D\n#define texture2DRect(s,c) texture2D(s,(c)*sgfx_rect_scale)\nuniform highp vec2 sgfx_rect_scale;\n";
        const char *projection=projected?(modern?
            "#define texture2DRectProj(s,c) textureProj(s,sgfx_rect_project(c))\n":
            "#define texture2DRectProj(s,c) texture2DProj(s,sgfx_rect_project(c))\n"):"";
        const char *helpers=projected?
            "highp vec3 sgfx_rect_project(highp vec3 c) { return vec3(c.xy*sgfx_rect_scale,c.z); }\n"
            "highp vec4 sgfx_rect_project(highp vec4 c) { return vec4(c.xy*sgfx_rect_scale,c.zw); }\n":"";
        size_t prefix_bytes=strlen(prefix),projection_bytes=strlen(projection),helper_bytes=strlen(helpers);
        size_t extra=prefix_bytes+projection_bytes+helper_bytes;
        char *out=malloc(bytes+extra+1);if(!out)goto bad;
        memcpy(out,source,at);memcpy(out+at,prefix,prefix_bytes);
        memcpy(out+at+prefix_bytes,projection,projection_bytes);
        memcpy(out+at+prefix_bytes+projection_bytes,helpers,helper_bytes);
        memcpy(out+at+extra,source+at,bytes-at+1);free(source);return out;
    }
    decls_len+=(size_t)snprintf(decls+decls_len,sizeof(decls)-decls_len,
        "#define sampler2DRect sampler2D\n"
        "#define texture2DRect(s,c) %s(s,(c)*sgfx_rect_scale_##s)\n"
        "uniform highp vec2 sgfx_rect_scale;\n"
        "#define sgfx_rect_scale_%s sgfx_rect_scale\n",
        modern?"texture":"texture2D",samplers[0]);
    for(unsigned k=1;k<n_rect && decls_len<sizeof(decls);k++) {
        decls_len+=(size_t)snprintf(decls+decls_len,sizeof(decls)-decls_len,
            "uniform highp vec2 sgfx_rect_scale_%s;\n",samplers[k]);
    }
    if(projected && decls_len<sizeof(decls)) {
        decls_len+=(size_t)snprintf(decls+decls_len,sizeof(decls)-decls_len,
            "#define texture2DRectProj(s,c) %s(s,sgfx_rect_project_m((c),sgfx_rect_scale_##s))\n"
            "highp vec3 sgfx_rect_project_m(highp vec3 c,highp vec2 r) { return vec3(c.xy*r,c.z); }\n"
            "highp vec4 sgfx_rect_project_m(highp vec4 c,highp vec2 r) { return vec4(c.xy*r,c.zw); }\n",
            modern?"textureProj":"texture2DProj");
    }
    if(decls_len>=sizeof(decls))goto bad;
    char *out=malloc(bytes+decls_len+1);if(!out)goto bad;
    memcpy(out,source,at);memcpy(out+at,decls,decls_len);
    memcpy(out+at+decls_len,source+at,bytes-at+1);free(source);return out;
bad:
    free(source);memset(samplers,0,SGFX_UI_RECT_SAMPLERS*SGFX_UI_SHADER_NAME);*out_count=0;return NULL;
}
char *sgfx_ui_shader_source(int32_t count,const char *const *parts,const int32_t *length,char sampler[SGFX_UI_SHADER_NAME])
{
    if(!sampler)return NULL;
    char samplers[SGFX_UI_RECT_SAMPLERS][SGFX_UI_SHADER_NAME];unsigned n=0;
    char *out=sgfx_ui_shader_source_multi(count,parts,length,samplers,&n);
    if(!out || n>1) {free(out);sampler[0]=0;return NULL;}
    if(n==1)memcpy(sampler,samplers[0],SGFX_UI_SHADER_NAME);else sampler[0]=0;
    return out;
}
