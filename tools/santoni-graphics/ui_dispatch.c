/* GLI calls use the exact retained20H392 slot/signature metadata. Resource
 * import is CPU staging; this code never exposes IOSurface memory for DMA. */
#include "ui_dispatch.h"
#include "ui_backend.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
bool sgfx_ui_bind(void *context)
{return context && sgfx_ui_context_bind(context);}
void sgfx_ui_unsupported(void *context,unsigned slot)
{sgfx_ui_context_fail(context,SGFX_UI_UNSUPPORTED,slot);}
void sgfx_ui_trace_slot(unsigned slot,const char *name)
{
    static uint64_t seen[17];
    static unsigned printed;
    if(slot>=1036u || printed>=120u)return;
    uint64_t mask=1ull<<(slot&63u);
    if(seen[slot>>6]&mask)return;
    seen[slot>>6]|=mask;
    printed++;
    fprintf(stderr,"UGG GL[%u]: slot=%u %s\n",printed,slot,name);
    (void)fflush(stderr);
}
_Noreturn void sgfx_ui_invalid(void *context)
{sgfx_ui_unsupported(context,UINT32_MAX);abort();}
void sgfx_ui_noop(void *context) {(void)context;}
static bool handle(void *context,GLhandleARB value,GLuint *out)
{
    if(!sgfx_ui_bind(context))return false;
    uintptr_t v=(uintptr_t)value;
    if(v>UINT32_MAX) {sgfx_ui_unsupported(context,UINT32_MAX);return false;}
    *out=(GLuint)v;return true;
}
static int unit(void *context)
{
    GLint active=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    if(active<(GLint)GL_TEXTURE0 || (unsigned)(active-GL_TEXTURE0)>=SGFX_UI_UNITS) {
        sgfx_ui_unsupported(context,342);return -1;
    }
    return active-(GLint)GL_TEXTURE0;
}
GLenum sgfx_ui_target(void *context,GLenum target)
{
    if(target!=GL_TEXTURE_2D && target!=GL_TEXTURE_RECTANGLE)return target;
    struct sgfx_ui_mesa *m=sgfx_ui_context_backend(context);int u=unit(context);
    if(!m || u<0)return GL_TEXTURE_2D;
    glBindTexture(GL_TEXTURE_2D,target==GL_TEXTURE_RECTANGLE?m->texture_rect[u]:m->texture_2d[u]);
    return GL_TEXTURE_2D;
}
void sgfx_ui_DeleteObjectARB(void *context,GLhandleARB object)
{
    GLuint name;if(!handle(context,object,&name))return;
    if(glIsProgram(name))glDeleteProgram(name);else glDeleteShader(name);
}
void sgfx_ui_GetObjectParameterivARB(void *context,GLhandleARB object,GLenum pname,GLint *out)
{
    GLuint name;if(!out || !handle(context,object,&name))return;
    bool program=glIsProgram(name);
    if(pname==GL_OBJECT_TYPE_ARB)*out=program?GL_PROGRAM_OBJECT_ARB:GL_SHADER_OBJECT_ARB;
    else if(program)glGetProgramiv(name,pname,out);
    else glGetShaderiv(name,pname==GL_OBJECT_SUBTYPE_ARB?GL_SHADER_TYPE:pname,out);
}
void sgfx_ui_GetInfoLogARB(void *context,GLhandleARB object,GLsizei size,GLsizei *length,GLcharARB *out)
{
    GLuint name;if(!handle(context,object,&name))return;
    if(glIsProgram(name))glGetProgramInfoLog(name,size,length,out);else glGetShaderInfoLog(name,size,length,out);
}
void sgfx_ui_GetAttachedObjectsARB(void *context,GLhandleARB object,GLsizei max,GLsizei *count,GLhandleARB *out)
{
    GLuint name;if(!handle(context,object,&name))return;
    if(max<0 || (max && !out) || (unsigned)max>64) {sgfx_ui_unsupported(context,631);return;}
    GLuint names[64];GLsizei n=0;glGetAttachedShaders(name,max,&n,names);
    if(n<0 || n>max) {sgfx_ui_unsupported(context,631);return;}
    for(GLsizei i=0;i<n;i++)out[i]=(GLhandleARB)(uintptr_t)names[i];
    if(count)*count=n;
}
GLhandleARB sgfx_ui_GetHandleARB(void *context,GLenum pname)
{
    if(!sgfx_ui_bind(context))return (GLhandleARB)0;
    if(pname!=GL_PROGRAM_OBJECT_ARB) {sgfx_ui_unsupported(context,601);return (GLhandleARB)0;}
    GLint name=0;glGetIntegerv(GL_CURRENT_PROGRAM,&name);return (GLhandleARB)(uintptr_t)(GLuint)name;
}
void sgfx_ui_Flush(void *context)
{
    static unsigned fl_seen;
    if(++fl_seen<=6) {fprintf(stderr,"UGG EAGL: Flush #%u\n",fl_seen);(void)fflush(stderr);}
    if(sgfx_ui_bind(context))sgfx_ui_context_flush(context);
}
void sgfx_ui_Finish(void *context) {sgfx_ui_Flush(context);}
void sgfx_ui_FinishObjectAPPLE(void *context,GLenum object,GLint name)
{(void)object;(void)name;sgfx_ui_Flush(context);}
GLboolean sgfx_ui_TestObjectAPPLE(void *context,GLenum object,GLuint name)
{(void)object;(void)name;return sgfx_ui_bind(context) && sgfx_ui_context_flush(context)?GL_TRUE:GL_FALSE;}
void sgfx_ui_BindTexture(void *context,GLenum target,GLuint name)
{
    sgfx_ui_trace_slot(5,"glBindTexture");
    if(!sgfx_ui_bind(context))return;
    struct sgfx_ui_mesa *m=sgfx_ui_context_backend(context);
    if(target==GL_TEXTURE_2D || target==GL_TEXTURE_RECTANGLE) {
        int u=unit(context);if(!m || u<0)return;
        (target==GL_TEXTURE_RECTANGLE?m->texture_rect:m->texture_2d)[u]=name;target=GL_TEXTURE_2D;
    }
    glBindTexture(target,name);
}
void sgfx_ui_DeleteTextures(void *context,GLsizei count,const GLuint *names)
{
    if(!sgfx_ui_bind(context))return;
    if(count<0 || (count && !names)) {sgfx_ui_unsupported(context,59);return;}
    struct sgfx_ui_mesa *m=sgfx_ui_context_backend(context);if(!m)return;
    for(GLsizei i=0;i<count;i++) {
        if(!sgfx_ui_context_forget(context,names[i]))return;
        for(unsigned u=0;u<SGFX_UI_UNITS;u++) {
            if(m->texture_2d[u]==names[i])m->texture_2d[u]=0;
            if(m->texture_rect[u]==names[i])m->texture_rect[u]=0;
        }
    }
    glDeleteTextures(count,names);
}
void sgfx_ui_TexImage2D(void *context,GLenum target,GLint level,GLint internal,
    GLsizei width,GLsizei height,GLint border,GLenum format,GLenum type,const void *pixels)
{
    if(!sgfx_ui_bind(context))return;target=sgfx_ui_target(context,target);
    GLint texture=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
    if((target==GL_TEXTURE_2D && !sgfx_ui_context_forget(context,(GLuint)texture)))return;
    if(format==GL_BGRA && (internal==GL_RGBA || internal==GL_RGBA8))internal=GL_BGRA;
    glTexImage2D(target,level,internal,width,height,border,format,type,pixels);
}
void sgfx_ui_TexSubImage2D(void *context,GLenum target,GLint level,GLint x,GLint y,
    GLsizei width,GLsizei height,GLenum format,GLenum type,const void *pixels)
{
    if(!sgfx_ui_bind(context))return;
    glTexSubImage2D(sgfx_ui_target(context,target),level,x,y,width,height,format,type,pixels);
}
void sgfx_ui_TexParameteri(void *context,GLenum target,GLenum pname,GLint value)
{if(sgfx_ui_bind(context))glTexParameteri(sgfx_ui_target(context,target),pname,value);}
void sgfx_ui_FramebufferTexture2DEXT(void *context,GLenum target,GLenum attachment,GLenum textarget,GLuint texture,GLint level)
{
    sgfx_ui_trace_slot(677,"glFramebufferTexture2DEXT");
    if(!sgfx_ui_bind(context))return;
    static unsigned fbo_seen;
    if(++fbo_seen<=6) {
        fprintf(stderr,"UGG EAGL: FboTex2D #%u tgt=0x%x att=0x%x textgt=0x%x tex=%u\n",fbo_seen,target,attachment,textarget,texture);
        (void)fflush(stderr);
    }
    if(textarget==GL_TEXTURE_RECTANGLE)textarget=GL_TEXTURE_2D;
    glFramebufferTexture2D(target,attachment,textarget,texture,level);
}
void sgfx_ui_BindFramebufferEXT(void *context,GLenum target,GLuint name)
{
    sgfx_ui_trace_slot(672,"glBindFramebufferEXT");
    if(sgfx_ui_bind(context))glBindFramebuffer(target,name);
}
void sgfx_ui_DeleteFramebuffersEXT(void *context,GLsizei count,const GLuint *names)
{if(sgfx_ui_bind(context))glDeleteFramebuffers(count,names);}
void sgfx_ui_ShaderSourceARB(void *context,GLhandleARB object,GLsizei count,const GLcharARB **text,const GLint *length)
{
    sgfx_ui_trace_slot(595,"glShaderSourceARB");
    GLuint name;if(!handle(context,object,&name))return;
    if(count<0 || count>64 || (count && !text)) {sgfx_ui_unsupported(context,595);return;}
    struct sgfx_ui_mesa *m=sgfx_ui_context_backend(context);if(!m)return;
    char samplers[SGFX_UI_RECT_SAMPLERS][SGFX_UI_SHADER_NAME];unsigned n_rect=0;
    char *source=sgfx_ui_shader_source_multi(count,(const char *const *)text,length,samplers,&n_rect);
    if(!source) {
        static unsigned bad_seen;
        if(++bad_seen<=4) {
            fprintf(stderr,"UGG GL SHADER BAD #%u cnt=%d head0=%.120s head1=%.120s\n",
                bad_seen,count,(count>0 && text[0])?text[0]:"",(count>1 && text[1])?text[1]:"");
            (void)fflush(stderr);
        }
        sgfx_ui_unsupported(context,595);return;
    }
    sgfx_ui_mesa_meta_lock(m);struct sgfx_ui_shader_record *shaders=sgfx_ui_mesa_shaders(m);
    unsigned index=SGFX_UI_SHADERS;
    for(unsigned i=0;i<SGFX_UI_SHADERS;i++)if(shaders[i].name==name) {index=i;break;}
    if(index==SGFX_UI_SHADERS)for(unsigned i=0;i<SGFX_UI_SHADERS;i++)if(!shaders[i].name || !glIsShader(shaders[i].name)) {index=i;break;}
    if(index==SGFX_UI_SHADERS) {sgfx_ui_mesa_meta_unlock(m);free(source);sgfx_ui_unsupported(context,595);return;}
    static unsigned sh_seen;
    if(++sh_seen<=6) {
        fprintf(stderr,"UGG GL SHADER #%u shader=%u n_rect=%u rect0='%s' head=%.160s\n",
            sh_seen,name,n_rect,n_rect?samplers[0]:"",source);
        (void)fflush(stderr);
    }
    const GLchar *part=source;glShaderSource(name,1,&part,NULL);free(source);
    shaders[index].name=name;shaders[index].rect_count=n_rect;
    memcpy(shaders[index].sampler,n_rect?samplers[0]:"",sizeof(shaders[index].sampler));
    memcpy(shaders[index].rect_samplers,samplers,sizeof(samplers));
    sgfx_ui_mesa_meta_unlock(m);
}
void sgfx_ui_LinkProgramARB(void *context,GLhandleARB object)
{
    sgfx_ui_trace_slot(599,"glLinkProgramARB");
    GLuint name;if(!handle(context,object,&name))return;
    struct sgfx_ui_mesa *m=sgfx_ui_context_backend(context);if(!m)return;
    sgfx_ui_mesa_meta_lock(m);
    struct sgfx_ui_shader_record *shaders=sgfx_ui_mesa_shaders(m);
    struct sgfx_ui_program_record *programs=sgfx_ui_mesa_programs(m);
    glLinkProgram(name);
    GLint linked=0;glGetProgramiv(name,GL_LINK_STATUS,&linked);
    if(!linked) {
        static unsigned link_fail;
        if(++link_fail<=6) {
            char logbuf[256]={0};GLsizei llen=0;
            glGetProgramInfoLog(name,(GLsizei)sizeof(logbuf)-1,&llen,logbuf);
            fprintf(stderr,"UGG EAGL: LinkProgram FAIL #%u prog=%u: %.200s\n",link_fail,name,logbuf);
            (void)fflush(stderr);
        }
        sgfx_ui_mesa_meta_unlock(m);return;
    }
    GLuint attached[64];GLsizei count=0;glGetAttachedShaders(name,64,&count,attached);
    if(count<0 || count>64) {sgfx_ui_mesa_meta_unlock(m);sgfx_ui_unsupported(context,597);return;}
    char unique[SGFX_UI_RECT_SAMPLERS][SGFX_UI_SHADER_NAME];unsigned n_rect=0;
    for(GLsizei i=0;i<count;i++) {
        for(unsigned s=0;s<SGFX_UI_SHADERS;s++) {
            if(shaders[s].name!=attached[i])continue;
            unsigned sc=shaders[s].rect_count;
            if(!sc && shaders[s].sampler[0])sc=1;
            for(unsigned k=0;k<sc;k++) {
                const char *sname=(k==0 && !shaders[s].rect_count)?shaders[s].sampler:shaders[s].rect_samplers[k];
                if(!sname[0])continue;
                unsigned f=0;while(f<n_rect && strcmp(unique[f],sname))f++;
                if(f==n_rect) {
                    if(n_rect>=SGFX_UI_RECT_SAMPLERS) {sgfx_ui_mesa_meta_unlock(m);sgfx_ui_unsupported(context,597);return;}
                    memcpy(unique[n_rect++],sname,SGFX_UI_SHADER_NAME);
                }
            }
        }
    }
    unsigned index=SGFX_UI_SHADERS;
    for(unsigned i=0;i<SGFX_UI_SHADERS;i++)if(programs[i].name==name) {index=i;break;}
    if(index==SGFX_UI_SHADERS)for(unsigned i=0;i<SGFX_UI_SHADERS;i++)if(!programs[i].name || !glIsProgram(programs[i].name)) {index=i;break;}
    if(index==SGFX_UI_SHADERS) {sgfx_ui_mesa_meta_unlock(m);sgfx_ui_unsupported(context,597);return;}
    programs[index].name=name;programs[index].scale=programs[index].sampler=-1;programs[index].rect_count=n_rect;
    for(unsigned k=0;k<SGFX_UI_RECT_SAMPLERS;k++)programs[index].scales[k]=programs[index].samplers[k]=-1;
    for(unsigned k=0;k<n_rect;k++) {
        char uname[SGFX_UI_SHADER_NAME+24];
        if(k==0)snprintf(uname,sizeof(uname),"sgfx_rect_scale");
        else snprintf(uname,sizeof(uname),"sgfx_rect_scale_%s",unique[k]);
        programs[index].scales[k]=glGetUniformLocation(name,uname);
        programs[index].samplers[k]=glGetUniformLocation(name,unique[k]);
    }
    if(n_rect>0) {
        programs[index].scale=programs[index].scales[0];
        programs[index].sampler=programs[index].samplers[0];
    }
    sgfx_ui_mesa_meta_unlock(m);
}
static bool before_draw(void *context)
{
    if(!sgfx_ui_bind(context))return false;
    struct sgfx_ui_mesa *m=sgfx_ui_context_backend(context);if(!m)return false;
    GLint program=0,active=0;
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    sgfx_ui_mesa_meta_lock(m);struct sgfx_ui_program_record *programs=sgfx_ui_mesa_programs(m);
    unsigned rect_count=0;GLint scales[SGFX_UI_RECT_SAMPLERS],samplers[SGFX_UI_RECT_SAMPLERS];
    for(unsigned i=0;i<SGFX_UI_SHADERS;i++) {
        if(program>0 && programs[i].name==(uint32_t)program) {
            rect_count=programs[i].rect_count;
            if(!rect_count && programs[i].scale>=0) {
                rect_count=1;scales[0]=programs[i].scale;samplers[0]=programs[i].sampler;
            } else {
                for(unsigned k=0;k<rect_count && k<SGFX_UI_RECT_SAMPLERS;k++) {
                    scales[k]=programs[i].scales[k];samplers[k]=programs[i].samplers[k];
                }
            }
            break;
        }
    }
    sgfx_ui_mesa_meta_unlock(m);
    GLint rect_units[SGFX_UI_RECT_SAMPLERS];
    for(unsigned k=0;k<rect_count;k++) {
        rect_units[k]=-1;
        if(scales[k]<0)continue;
        if(samplers[k]<0) {sgfx_ui_unsupported(context,65);return false;}
        glGetUniformiv((GLuint)program,samplers[k],&rect_units[k]);
        if(rect_units[k]<0 || (unsigned)rect_units[k]>=SGFX_UI_UNITS) {sgfx_ui_unsupported(context,65);return false;}
    }
    for(unsigned u=0;u<SGFX_UI_UNITS;u++) {
        if((m->texture_2d[u] && !sgfx_ui_context_refresh(context,m->texture_2d[u])) ||
            (m->texture_rect[u] && !sgfx_ui_context_refresh(context,m->texture_rect[u]))) {
            glActiveTexture((GLenum)active);return false;
        }
        GLint matched_scale=-1;
        for(unsigned k=0;k<rect_count;k++)if(rect_units[k]==(GLint)u && scales[k]>=0) {matched_scale=scales[k];break;}
        if(m->texture_2d[u] || m->texture_rect[u] || matched_scale>=0) {
            glActiveTexture(GL_TEXTURE0+u);glBindTexture(GL_TEXTURE_2D,matched_scale>=0?m->texture_rect[u]:m->texture_2d[u]);
            for(unsigned k=0;k<rect_count;k++) {
                if(rect_units[k]!=(GLint)u || scales[k]<0)continue;
                GLint width=0,height=0;
                glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
                glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
                if(width<=0 || height<=0) {
                    static unsigned dim_fail;
                    if(++dim_fail<=6) {
                        fprintf(stderr,"UGG EAGL: before_draw dim_fail prog=%d k=%u u=%u tex=%u w=%d h=%d\n",
                            (int)program,k,u,m->texture_rect[u],(int)width,(int)height);
                        (void)fflush(stderr);
                    }
                    glActiveTexture((GLenum)active);sgfx_ui_unsupported(context,65);return false;
                }
                glUniform2f(scales[k],1.0f/(GLfloat)width,1.0f/(GLfloat)height);
            }
        }
    }
    glActiveTexture((GLenum)active);
    return true;
}
static void after_draw(void *context)
{
    GLint fbo=0,type=0,name=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&fbo);
    if(fbo) {
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&type);
        if(type==GL_TEXTURE || type==GL_RENDERBUFFER)
            glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&name);
    }
    static unsigned draw_seen;
    if(++draw_seen<=8) {
        fprintf(stderr,"UGG EAGL: after_draw #%u fbo=%d type=0x%x name=%d\n",draw_seen,(int)fbo,(unsigned)type,(int)name);
        (void)fflush(stderr);
    }
    if(!fbo || type!=GL_TEXTURE)return;
    if(name>0)sgfx_ui_context_dirty(context,(GLuint)name);
}
void sgfx_ui_DrawArrays(void *context,GLenum mode,GLint first,GLsizei count)
{if(before_draw(context)) {glDrawArrays(mode,first,count);after_draw(context);}}
void sgfx_ui_DrawElements(void *context,GLenum mode,GLsizei count,GLenum type,const void *indices)
{if(before_draw(context)) {glDrawElements(mode,count,type,indices);after_draw(context);}}
void sgfx_ui_DrawArraysInstanced(void *context,GLenum mode,GLint first,GLsizei count,GLsizei instances)
{if(before_draw(context)) {glDrawArraysInstanced(mode,first,count,instances);after_draw(context);}}
void sgfx_ui_DrawElementsInstanced(void *context,GLenum mode,GLsizei count,GLenum type,const void *indices,GLsizei instances)
{if(before_draw(context)) {glDrawElementsInstanced(mode,count,type,indices,instances);after_draw(context);}}
void sgfx_ui_Clear(void *context,GLbitfield mask)
{if(sgfx_ui_bind(context)) {glClear(mask);after_draw(context);}}
void sgfx_ui_ClearBufferiv(void *context,GLenum buffer,GLint draw,const GLint *value)
{if(sgfx_ui_bind(context)) {glClearBufferiv(buffer,draw,value);after_draw(context);}}
void sgfx_ui_ClearBufferuiv(void *context,GLenum buffer,GLint draw,const GLuint *value)
{if(sgfx_ui_bind(context)) {glClearBufferuiv(buffer,draw,value);after_draw(context);}}
void sgfx_ui_ClearBufferfv(void *context,GLenum buffer,GLint draw,const GLfloat *value)
{if(sgfx_ui_bind(context)) {glClearBufferfv(buffer,draw,value);after_draw(context);}}
void sgfx_ui_ClearBufferfi(void *context,GLenum buffer,GLint draw,GLfloat depth,GLint stencil)
{if(sgfx_ui_bind(context)) {glClearBufferfi(buffer,draw,depth,stencil);after_draw(context);}}
void sgfx_ui_DrawRangeElements(void *context,GLenum mode,GLuint start,GLuint end,GLsizei count,GLenum type,const void *indices)
{if(before_draw(context)) {glDrawRangeElements(mode,start,end,count,type,indices);after_draw(context);}}
const GLubyte *sgfx_ui_GetString(void *context,GLenum name)
{
    if(!sgfx_ui_bind(context))return NULL;
    /* Retained20H392 recognizes0x8a1e as its separate private extension list.
     * Santoni implements none of those private extensions. Do not ask Mesa
     * to interpret this enum or consume the caller's existing GL error. */
    if(name==0x8a1e)return (const GLubyte *)"";
    return glGetString(name);
}
GLenum sgfx_ui_GetError(void *context)
{
    sgfx_ui_trace_slot(102,"glGetError");
    if(!sgfx_ui_bind(context))return GL_INVALID_OPERATION;
    GLenum err=glGetError();
    if(err!=GL_NO_ERROR) {
        static unsigned err_seen;
        if(++err_seen<=12) {fprintf(stderr,"UGG EAGL: glGetError #%u -> 0x%x\n",err_seen,(unsigned)err);(void)fflush(stderr);}
    }
    return err;
}
void sgfx_ui_GetIntegerv(void *context,GLenum pname,GLint *out)
{
    sgfx_ui_trace_slot(104,"glGetIntegerv");
    if(!out || !sgfx_ui_bind(context))return;
    if(pname==GL_TEXTURE_BINDING_2D || pname==GL_TEXTURE_BINDING_RECTANGLE) {
        struct sgfx_ui_mesa *m=sgfx_ui_context_backend(context);int u=unit(context);if(!m || u<0)return;
        *out=(GLint)(pname==GL_TEXTURE_BINDING_RECTANGLE?m->texture_rect[u]:m->texture_2d[u]);
    } else glGetIntegerv(pname,out);
}
/* CoreAnimation on iOS 16 invokes these diagnostic/hint APPLE entry points
 * routinely. Treating them as non-fatal no-ops (as in ios-sweet_k6a) avoids
 * permanently poisoning the EAGLSharegroup on the first frame. */
void sgfx_ui_FramebufferParameterivAPPLE(void *context,GLenum target,GLenum pname,const GLint *params)
{(void)target;(void)pname;(void)params;(void)sgfx_ui_bind(context);}
void sgfx_ui_GetFramebufferParameterivAPPLE(void *context,GLenum target,GLenum pname,GLint *params)
{(void)target;(void)pname;if(params)*params=0;(void)sgfx_ui_bind(context);}
void sgfx_ui_LabelObjectWithResponsibleProcessAPPLE(void *context,GLenum object,GLuint name,GLint process)
{(void)object;(void)name;(void)process;(void)sgfx_ui_bind(context);}
