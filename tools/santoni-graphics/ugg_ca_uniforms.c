/* CoreAnimation filter uniform table hook for iOS 16.7.16 (20H392).
 * Ported from nonrootus/ios-sweet_k6a userland/gpu/sweet-ca-uniforms.c.
 * Strictly guarded by the exact 20H392 dyld shared cache UUID and expected
 * QuartzCore vtable function pointer; applies a process-local COW page update. */
#include <dlfcn.h>
#include <mach/mach.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uuid/uuid.h>

typedef void (*ugg_ca_uniform_fn)(void *, unsigned, size_t, size_t, const float *);
static ugg_ca_uniform_fn original_uniform;
static float function_values[90][20];
static uint8_t function_given[90];

static void
forward_uniform(void *context, unsigned index, size_t components, size_t count,
    const float *values)
{
    const uint8_t *function = *(const uint8_t *const *)((const uint8_t *)context + 0x10);
    if (function != NULL) {
        unsigned fn_id = function[0x10];
        if (fn_id < 90u && index == 0u && values != NULL && components != 0u &&
            count != 0u && components <= 20u && count <= 20u / components) {
            memcpy(function_values[fn_id], values, components * count * sizeof(values[0]));
            function_given[fn_id] = (uint8_t)(components * count);
        }
    }
    original_uniform(context, index, components, count, values);
}

void
ugg_install_ca_uniforms(void)
{
    static const uuid_t cache_uuid = {
        0x8f, 0x97, 0x04, 0x52, 0xc9, 0xe3, 0x3e, 0x88,
        0xb1, 0x14, 0xfe, 0xb1, 0x86, 0x4b, 0xc9, 0xe0,
    };
    const char *name = getprogname();
    bool (*get_uuid)(uuid_t) = NULL;
    const void *(*get_range)(size_t *) = NULL;
    void *sym_uuid = dlsym(RTLD_DEFAULT, "_dyld_get_shared_cache_uuid");
    void *sym_range = dlsym(RTLD_DEFAULT, "_dyld_get_shared_cache_range");
    if (sym_uuid) memcpy(&get_uuid, &sym_uuid, sizeof(get_uuid));
    if (sym_range) memcpy(&get_range, &sym_range, sizeof(get_range));
    uuid_t actual;
    if (name == NULL || strcmp(name, "backboardd") != 0 || get_uuid == NULL ||
        !get_uuid(actual) || memcmp(actual, cache_uuid, sizeof(actual)) != 0 || get_range == NULL) {
        return;
    }

    const uintptr_t cache_base = 0x180000000UL;
    const uintptr_t slot_offset = 0x1d5b2f6e8UL + 0x10UL + 0x388UL - cache_base;
    const uintptr_t original_offset = 0x1884b21acUL - cache_base;
    size_t size = 0;
    uintptr_t cache = (uintptr_t)get_range(&size);
    if (cache == 0 || size < slot_offset + sizeof(uintptr_t) || size <= original_offset) {
        return;
    }

    uintptr_t *slot = (uintptr_t *)(cache + slot_offset);
    uintptr_t expected = cache + original_offset;
    if (*slot != expected) {
        fputs("UGG CA: filter uniform slot mismatch\n", stderr);
        return;
    }
    vm_address_t page = (vm_address_t)slot & ~(vm_address_t)(vm_page_size - 1);
    kern_return_t rc = vm_protect(mach_task_self(), page, vm_page_size, false,
        VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
    if (rc != KERN_SUCCESS) {
        fprintf(stderr, "UGG CA: filter uniform table protection rc=%d\n", rc);
        return;
    }

    uintptr_t fn_addr = expected;
    memcpy(&original_uniform, &fn_addr, sizeof(original_uniform));
    *slot = (uintptr_t)forward_uniform;
    rc = vm_protect(mach_task_self(), page, vm_page_size, false, VM_PROT_READ);
    fprintf(stderr, "UGG CA: filter uniform hook installed, restore rc=%d\n", rc);
}
