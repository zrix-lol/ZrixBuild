// Standard fishhook API (clean-room implementation for arm64). Rebinds symbols by rewriting the
// lazy/non-lazy symbol pointers inside this process's own Mach-O images (works through __DATA_CONST).
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct rebinding {
    const char *name;      // symbol name to intercept
    void *replacement;     // function to call instead
    void **replaced;       // set to the original pointer, may be NULL
};

// Rebind symbols in all loaded images (except the dyld shared cache, which is not in the image list).
// Returns 0 on success, -1 if no image could be processed.
int rebind_symbols(struct rebinding rebindings[], size_t rebindings_nel);

// Rebind symbols only in the image whose Mach-O header is `header`, loaded at slide `slide`.
int rebind_symbols_image(void *header, intptr_t slide, struct rebinding rebindings[], size_t rebindings_nel);

#ifdef __cplusplus
}
#endif
