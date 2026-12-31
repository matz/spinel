/* Follows the pointers of a linked archive's data, in the import probe the
 * recorder builds: one that leads to code would let Init run a native
 * function no stand-in sees.
 *   import-probe PROBE NM_LIST NAME...
 * NM_LIST is `nm -P PROBE`. Prints a line for each function or shared
 * library reached. A run, not a read of the file, so that the addresses are
 * the loader's and what a constructor stored is seen too. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <mach-o/loader.h>
#include <mach-o/dyld.h>
#else
#include <elf.h>
#endif

typedef struct { uintptr_t at, size; char *name; int seen; } Sym;
typedef struct { uintptr_t at, end; int code; } Sect;
static Sym *syms; static size_t nsyms;
static Sect *sects; static size_t nsects;
char sp_cext_scan_anchor = 1;

static void die(const char *what) { fprintf(stderr, "import scan: %s\n", what); exit(1); }
static void *grown(void *p, size_t n, size_t size) {
    p = realloc(p, (n + 1) * size);
    if (!p) die("out of memory");
    return p;
}
static void add_section(uintptr_t at, uintptr_t size, int code) {
    if (!at || !size) return;
    sects = grown(sects, nsects, sizeof *sects);
    sects[nsects++] = (Sect){at, at + size, code};
}
#ifdef __APPLE__
static void read_sections(const char *path) {
    (void)path;
    const struct mach_header_64 *head = (const struct mach_header_64 *)_dyld_get_image_header(0);
    const char *p = (const char *)(head + 1);
    for (uint32_t i = 0; i < head->ncmds; i++) {
        const struct load_command *lc = (const struct load_command *)p;
        if (lc->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *seg = (const struct segment_command_64 *)p;
            const struct section_64 *s = (const struct section_64 *)(seg + 1);
            for (uint32_t j = 0; j < seg->nsects; j++)
                add_section((uintptr_t)s[j].addr, (uintptr_t)s[j].size,
                            (s[j].flags & (S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS)) != 0);
        }
        p += lc->cmdsize;
    }
}
#else
static void read_sections(const char *path) {
    FILE *f = fopen(path, "rb");
    Elf64_Ehdr head;
    if (!f || fread(&head, sizeof head, 1, f) != 1 || memcmp(head.e_ident, ELFMAG, SELFMAG) ||
        head.e_ident[EI_CLASS] != ELFCLASS64) die("not a 64-bit ELF program");
    for (int i = 0; i < head.e_shnum; i++) {
        Elf64_Shdr s;
        if (fseek(f, (long)(head.e_shoff + (Elf64_Off)i * head.e_shentsize), SEEK_SET) || fread(&s, sizeof s, 1, f) != 1)
            die("unreadable section table");
        if ((s.sh_flags & SHF_ALLOC) && !(s.sh_flags & SHF_TLS))
            add_section((uintptr_t)s.sh_addr, (uintptr_t)s.sh_size, (s.sh_flags & SHF_EXECINSTR) != 0);
    }
    fclose(f);
}
#endif
static int by_address(const void *a, const void *b) {
    const Sym *x = a, *y = b;
    return x->at < y->at ? -1 : x->at > y->at;
}
static void read_symbols(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) die("no symbol list");
    static char line[65536], name[65536];
    while (fgets(line, sizeof line, f)) {
        char type; unsigned long long at, size = 0;
        if (sscanf(line, "%65535s %c %llx %llx", name, &type, &at, &size) < 3) continue;
        if (strchr("UNaA-", type)) continue;
        syms = grown(syms, nsyms, sizeof *syms);
        syms[nsyms] = (Sym){(uintptr_t)at, (uintptr_t)size, strdup(name), 0};
        if (!syms[nsyms++].name) die("out of memory");
    }
    fclose(f);
    qsort(syms, nsyms, sizeof *syms, by_address);
}
static const Sect *section_of(uintptr_t at) {
    for (size_t i = 0; i < nsects; i++) if (at >= sects[i].at && at < sects[i].end) return &sects[i];
    return NULL;
}
/* the last symbol at or below `at` in its section; the widest of its aliases */
static Sym *symbol_of(uintptr_t at, const Sect *in) {
    Sym *best = NULL;
    for (size_t i = 0; i < nsyms && syms[i].at <= at; i++)
        if (syms[i].at >= in->at && (!best || syms[i].at > best->at || syms[i].size > best->size)) best = &syms[i];
    return best;
}

typedef struct { uintptr_t at, end; } Range;
static Range *work; static size_t nwork;
static void add_range(uintptr_t at, uintptr_t end) {
    for (size_t i = 0; i < nwork; i++) if (at >= work[i].at && end <= work[i].end) return;
    work = grown(work, nwork, sizeof *work);
    work[nwork++] = (Range){at, end};
}
/* the object `at` lies in: its symbol's, or without one (a string literal, a
 * stripped name, Mach-O's sizeless symbols) up to the next symbol */
static void add_object(uintptr_t at, const Sect *in) {
    Sym *sym = symbol_of(at, in);
    if (sym && sym->size && at < sym->at + sym->size) { add_range(sym->at, sym->at + sym->size); return; }
    uintptr_t end = in->end;
    for (size_t i = 0; i < nsyms; i++) if (syms[i].at > at) { if (syms[i].at < end) end = syms[i].at; break; }
    add_range(sym && !sym->size ? sym->at : at, end);
}

int sp_cext_import_scan(int argc, char **argv) {
    if (argc < 4) die("usage");
    read_sections(argv[1]);
    read_symbols(argv[2]);
    uintptr_t slide = 0; int anchored = 0;
    for (size_t i = 0; i < nsyms; i++)
        if (!strcmp(syms[i].name + (syms[i].name[0] == '_'), "sp_cext_scan_anchor")) {
            slide = (uintptr_t)&sp_cext_scan_anchor - syms[i].at; anchored = 1;
        }
    if (!anchored) die("no symbols");
    for (int k = 3; k < argc; k++) {
        int found = 0;
        for (size_t i = 0; i < nsyms; i++) {
            if (strcmp(syms[i].name, argv[k])) continue;
            const Sect *in = section_of(syms[i].at);
            if (in) { add_object(syms[i].at, in); found = 1; }
        }
        if (!found) die("data without a section");
    }
    Dl_info own, info;
    if (!dladdr(&sp_cext_scan_anchor, &own)) die("no program image");
    for (size_t w = 0; w < nwork; w++) {
        const size_t word = sizeof(uintptr_t);
        uintptr_t end = work[w].end;
        for (uintptr_t p = (work[w].at + word - 1) / word * word; p + word <= end; p += word) {
            uintptr_t value;
            memcpy(&value, (const void *)(p + slide), word);
            const Sect *in = value ? section_of(value - slide) : NULL;
            if (!in) {
                if (value && dladdr((void *)value, &info) && info.dli_fbase != own.dli_fbase)
                    puts(info.dli_sname ? info.dli_sname : info.dli_fname);
                continue;
            }
            if (!in->code) { add_object(value - slide, in); continue; }
            Sym *sym = symbol_of(value - slide, in);
            if (!sym) puts("a function");
            else if (!sym->seen) { sym->seen = 1; puts(sym->name); }
        }
    }
    return 0;
}
