// fishhook.c - clean-room implementation of the fishhook rebinding algorithm for arm64.
// Walks each image's LC_SEGMENT_64 / LC_SYMTAB / LC_DYSYMTAB commands, finds the lazy and
// non-lazy symbol pointer sections, resolves each pointer through the indirect symbol table
// and the string table, and replaces matching symbols. Pointers live in __DATA_CONST on modern
// iOS, so the section is vm_protect'ed VM_PROT_READ|WRITE|COPY before writing.
#include "fishhook.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>

static void perform_rebinding_with_section(struct rebinding rebindings[], size_t rebindings_nel,
                                           const struct section_64 *section, intptr_t slide,
                                           const struct nlist_64 *symtab, const char *strtab,
                                           const uint32_t *indirect_symtab) {
    const uint32_t *indirect_symbol_indices = indirect_symtab + section->reserved1;
    void **indirect_symbol_bindings = (void **)((uintptr_t)slide + section->addr);

    if (section->size == 0) return;
    // __DATA_CONST is mapped read-only on modern iOS: make our own writable copy of the pages.
    vm_protect(mach_task_self(), (vm_address_t)indirect_symbol_bindings, section->size, 0,
               VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);

    for (size_t i = 0; i < section->size / sizeof(void *); i++) {
        const uint32_t symtab_index = indirect_symbol_indices[i];
        if (symtab_index == INDIRECT_SYMBOL_ABS || symtab_index == INDIRECT_SYMBOL_LOCAL ||
            symtab_index == (INDIRECT_SYMBOL_ABS | INDIRECT_SYMBOL_LOCAL)) continue;
        const uint32_t strtab_offset = symtab[symtab_index].n_un.n_strx;
        const char *symbol_name = strtab + strtab_offset;
        struct rebinding *match = NULL;
        for (size_t j = 0; j < rebindings_nel; j++) {
            if (symbol_name[0] == rebindings[j].name[0] && strcmp(&symbol_name[1], &rebindings[j].name[1]) == 0) {
                match = &rebindings[j];
                break;
            }
        }
        if (!match) continue;
        void *original = indirect_symbol_bindings[i];
        if (!original) continue;                    // unresolved pointer: nothing to replace
        if (match->replaced) *match->replaced = original;
        indirect_symbol_bindings[i] = match->replacement;
    }
}

int rebind_symbols_image(void *header, intptr_t slide, struct rebinding rebindings[], size_t rebindings_nel) {
    const struct mach_header_64 *mh = (const struct mach_header_64 *)header;
    const struct segment_command_64 *linkedit = NULL;
    const struct symtab_command *symtab_cmd = NULL;
    const struct dysymtab_command *dysymtab_cmd = NULL;

    uintptr_t cur = (uintptr_t)header + sizeof(struct mach_header_64);
    for (uint32_t i = 0; i < mh->ncmds; i++) {
        const struct load_command *cmd = (const struct load_command *)cur;
        if (cmd->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *seg = (const struct segment_command_64 *)cur;
            if (strcmp(seg->segname, SEG_LINKEDIT) == 0) linkedit = seg;
        } else if (cmd->cmd == LC_SYMTAB) {
            symtab_cmd = (const struct symtab_command *)cur;
        } else if (cmd->cmd == LC_DYSYMTAB) {
            dysymtab_cmd = (const struct dysymtab_command *)cur;
        }
        cur += cmd->cmdsize;
    }
    if (!symtab_cmd || !dysymtab_cmd || !linkedit || dysymtab_cmd->nindirectsyms == 0) return -1;

    const uintptr_t linkedit_base = (uintptr_t)slide + linkedit->vmaddr - linkedit->fileoff;
    const struct nlist_64 *symtab = (const struct nlist_64 *)(linkedit_base + symtab_cmd->symoff);
    const char *strtab = (const char *)(linkedit_base + symtab_cmd->stroff);
    const uint32_t *indirect_symtab = (const uint32_t *)(linkedit_base + dysymtab_cmd->indirectsymoff);

    cur = (uintptr_t)header + sizeof(struct mach_header_64);
    for (uint32_t i = 0; i < mh->ncmds; i++) {
        const struct load_command *cmd = (const struct load_command *)cur;
        if (cmd->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *seg = (const struct segment_command_64 *)cur;
            if (strcmp(seg->segname, SEG_DATA) != 0 && strcmp(seg->segname, "__DATA_CONST") != 0) {
                cur += cmd->cmdsize;
                continue;
            }
            const struct section_64 *sections = (const struct section_64 *)((uintptr_t)seg + sizeof(struct segment_command_64));
            for (uint32_t j = 0; j < seg->nsects; j++) {
                const uint8_t type = sections[j].flags & SECTION_TYPE;
                if (type == S_LAZY_SYMBOL_POINTERS || type == S_NON_LAZY_SYMBOL_POINTERS)
                    perform_rebinding_with_section(rebindings, rebindings_nel, &sections[j], slide, symtab, strtab, indirect_symtab);
            }
        }
        cur += cmd->cmdsize;
    }
    return 0;
}

int rebind_symbols(struct rebinding rebindings[], size_t rebindings_nel) {
    int retval = -1;
    const uint32_t count = _dyld_image_count();
    for (uint32_t i = 0; i < count; i++) {
        if (rebind_symbols_image((void *)_dyld_get_image_header(i), _dyld_get_image_vmaddr_slide(i),
                                 rebindings, rebindings_nel) == 0) retval = 0;
    }
    return retval;
}
