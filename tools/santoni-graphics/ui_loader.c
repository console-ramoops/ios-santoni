/* Separate, explicitly selected backboardd & SpringBoard loader.
 * - In backboardd: loads content-addressed libsantoni-eagl.dylib and invokes
 *   sgfx_eagl_install() (kernel renderer admission checks executable identity).
 * - In SpringBoard (ported from nonrootus/ios-sweet_k6a sweet-renderer-loader.c):
 *   forces -[CIContext initWithOptions:] to set software_renderer=YES so
 *   CoreImage stays on the CPU instead of crashing on NULL Apple OpenGL ES. */
#include "ui_loader_config.h"
#include <CoreFoundation/CoreFoundation.h>
#include <objc/runtime.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <dlfcn.h>
#include <stdio.h>
#include <errno.h>
#ifndef RTLD_FIRST
#error "Darwin RTLD_FIRST is required for the exact-image install entry"
#endif
static pthread_mutex_t loader_lock=PTHREAD_MUTEX_INITIALIZER;
static bool attempted,result;
static void *framework_handle,*library_handle;
/* Keep the exact path as a string literal so Darwin emits the readonly
 * __cstring declaration required by the loader/image binding audit. */
static const char *const library_path=SANTONI_UI_LIBRARY_PATH;
static IMP ugg_ci_original_init;

static id ugg_ci_init_with_options(id self,SEL cmd,CFDictionaryRef options)
{
    CFMutableDictionaryRef forced=options?
        CFDictionaryCreateMutableCopy(NULL,0,options):
        CFDictionaryCreateMutable(NULL,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if(forced)CFDictionarySetValue(forced,CFSTR("software_renderer"),kCFBooleanTrue);
    id context=((id (*)(id,SEL,CFDictionaryRef))ugg_ci_original_init)(self,cmd,forced?forced:options);
    if(forced)CFRelease(forced);
    return context;
}
static void ugg_ci_on_cpu(void)
{
    if(ugg_ci_original_init)return;
    Class cls=objc_getClass("CIContext");
    Method method=cls?class_getInstanceMethod(cls,sel_registerName("initWithOptions:")):NULL;
    if(!method)return;
    ugg_ci_original_init=method_setImplementation(method,(IMP)ugg_ci_init_with_options);
    fputs("UGG CI: CoreImage contexts of SpringBoard forced to CPU renderer\n",stderr);
    (void)fflush(stderr);
}
static void ugg_ci_image_loaded(const struct mach_header *header)
{
    (void)header;
    ugg_ci_on_cpu();
}
static void loader_progress(unsigned stage)
{
    fprintf(stderr,"SANTONI GPU: EAGL loader enter stage=%u\n",stage);
    (void)fflush(stderr);
}
static bool library_path_valid(void)
{
    static const char prefix[]="/usr/local/lib/santoni-gpu-ui/",suffix[]="/libsantoni-eagl.dylib";
    size_t base=sizeof(prefix)-1;
    if(sizeof(SANTONI_UI_LIBRARY_PATH)-1!=base+64+sizeof(suffix)-1 ||
        memcmp(library_path,prefix,base) || strcmp(library_path+base+64,suffix))return false;
    for(unsigned i=0;i<64;i++) {
        unsigned char c=(unsigned char)library_path[base+i];
        if(!((c>='0' && c<='9') || (c>='a' && c<='f')))return false;
    }
    return true;
}
bool sgfx_ui_loader_start(void)
{
    pthread_mutex_lock(&loader_lock);
    if(attempted) {bool saved=result;pthread_mutex_unlock(&loader_lock);return saved;}
    attempted=true;unsigned stage=1;loader_progress(stage);
    if(getuid()!=501)goto done;
    stage=2;loader_progress(stage);if(!library_path_valid())goto done;
    /* Register EAGL's Objective-C classes explicitly, without binding the
     * Mesa library's GL entry points to the system OpenGLES implementation. */
    stage=3;loader_progress(stage);
    framework_handle=dlopen("/System/Library/Frameworks/OpenGLES.framework/OpenGLES",RTLD_NOW|RTLD_LOCAL);
    if(!framework_handle)goto done;
    stage=4;loader_progress(stage);library_handle=dlopen(library_path,RTLD_NOW|RTLD_LOCAL|RTLD_FIRST);
    if(!library_handle)goto done;
    stage=5;loader_progress(stage);(void)dlerror();void *symbol=dlsym(library_handle,"sgfx_eagl_install");
    const char *error=dlerror();if(error || !symbol)goto done;
    bool (*install)(void);
    _Static_assert(sizeof(install)==sizeof(symbol),"Darwin function/data pointer geometry");
    memcpy(&install,&symbol,sizeof(install));stage=6;loader_progress(stage);result=install();
done:
    /* Retain every successful dlopen, including failure paths: a runtime
     * race may have observed an implementation pointer before rollback. */
    fprintf(stderr,"SANTONI GPU: EAGL loader installed=%u stage=%u\n",result?1u:0u,stage);
    (void)fflush(stderr);
    pthread_mutex_unlock(&loader_lock);return result;
}
#ifndef SANTONI_UI_LOADER_TEST_NO_CONSTRUCTOR
__attribute__((constructor)) static void loader_initialize(void)
{
    /* No stdio or loader mutex is acquired before this constructor marker.
     * A failed diagnostic must not change the installer's incoming errno. */
    static const char entry[]="SANTONI GPU: EAGL loader constructor entry\n";
    int saved_errno=errno;
    (void)write(STDERR_FILENO,entry,sizeof(entry)-1);
    errno=saved_errno;
    const char *prog=getprogname();
    if(prog && strcmp(prog,"SpringBoard")==0) {
        ugg_ci_on_cpu();
        objc_addLoadImageFunc(ugg_ci_image_loaded);
        return;
    }
    (void)sgfx_ui_loader_start();
}
#endif
