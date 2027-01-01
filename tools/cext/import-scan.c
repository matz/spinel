/* Follows the pointers of a linked archive's data, in the import probe the
 * recorder builds: one that leads to code would let Init run a native
 * function no stand-in sees.
 *   import-probe PROBE NM_LIST NAME...
 * NM_LIST is `nm -P PROBE`. Prints a line for each thing reached that is
 * not the archives' own data: `f NAME` for a function, `d NAME` for a shared
 * library's data, `?` for what has no name to check (a stripped function,
 * memory a constructor allocated). A run, not a read of the file, so that
 * the addresses are the loader's and what a constructor stored is seen too.
 * Every offset is read, as a packed struct aligns nothing. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/loader.h>
#include <mach-o/dyld.h>
#else
#include <elf.h>
#endif

typedef struct { uintptr_t at, size; char *name; } Sym;
typedef struct { uintptr_t at, end; int code; } Sect;
/* what the program shares with its libraries, by address: a function's PLT entry, an object copied into it */
typedef struct { uintptr_t at; char *name; int code; } Shared;
static Sym *syms; static size_t nsyms;
static Sect *sects; static size_t nsects;
static Shared *shared; static size_t nshared;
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
#if defined(__x86_64__)
#define COPY_RELOCATION R_X86_64_COPY
#elif defined(__aarch64__)
#define COPY_RELOCATION R_AARCH64_COPY
#endif
static uintptr_t *copies; static size_t ncopies;
/* Where the loader copies a library's object into the program, for code that reads it directly. */
static void read_copies(FILE *f, const Elf64_Shdr *table) {
#ifdef COPY_RELOCATION
    for (Elf64_Xword i = 0; i < table->sh_size / sizeof(Elf64_Rela); i++) {
        Elf64_Rela rel;
        if (fseek(f, (long)(table->sh_offset + i * sizeof rel), SEEK_SET) || fread(&rel, sizeof rel, 1, f) != 1)
            die("unreadable relocations");
        if (ELF64_R_TYPE(rel.r_info) != COPY_RELOCATION) continue;
        copies = grown(copies, ncopies, sizeof *copies);
        copies[ncopies++] = (uintptr_t)rel.r_offset;
    }
#else
    (void)f; (void)table;
#endif
}
/* Is the program's defined object at `at` a library's? One of its own that a library reads is a dynamic symbol too. */
static int is_copy(uintptr_t at) {
#ifdef COPY_RELOCATION
    for (size_t i = 0; i < ncopies; i++) if (copies[i] == at) return 1;
    return 0;
#else
    (void)at;
    return 1;   /* (not told apart on this machine) */
#endif
}
/* The dynamic symbols that have an address here: an undefined one is a function's PLT entry, whose address the
 * program takes for the function's; a defined object counts where it is a library's, copied here. */
static void read_dynamic(FILE *f, const Elf64_Shdr *table, const Elf64_Shdr *strings) {
    char *names = grown(NULL, (size_t)strings->sh_size, 1);
    if (fseek(f, (long)strings->sh_offset, SEEK_SET) || fread(names, 1, (size_t)strings->sh_size, f) != strings->sh_size)
        die("unreadable symbol names");
    names[strings->sh_size] = 0;
    for (Elf64_Xword i = 0; i < table->sh_size / sizeof(Elf64_Sym); i++) {
        Elf64_Sym sym;
        if (fseek(f, (long)(table->sh_offset + i * sizeof sym), SEEK_SET) || fread(&sym, sizeof sym, 1, f) != 1)
            die("unreadable symbol table");
        int code = ELF64_ST_TYPE(sym.st_info) == STT_FUNC;
        if (!sym.st_value || sym.st_name >= strings->sh_size || (sym.st_shndx != SHN_UNDEF && (code || !is_copy((uintptr_t)sym.st_value)))) continue;
        shared = grown(shared, nshared, sizeof *shared);
        shared[nshared++] = (Shared){(uintptr_t)sym.st_value, names + sym.st_name, code};
    }
}
static Elf64_Shdr section_header(FILE *f, const Elf64_Ehdr *head, Elf64_Word i) {
    Elf64_Shdr s;
    if (fseek(f, (long)(head->e_shoff + (Elf64_Off)i * head->e_shentsize), SEEK_SET) || fread(&s, sizeof s, 1, f) != 1)
        die("unreadable section table");
    return s;
}
static void read_sections(const char *path) {
    FILE *f = fopen(path, "rb");
    Elf64_Ehdr head;
    if (!f || fread(&head, sizeof head, 1, f) != 1 || memcmp(head.e_ident, ELFMAG, SELFMAG) ||
        head.e_ident[EI_CLASS] != ELFCLASS64) die("not a 64-bit ELF program");
    for (int i = 0; i < head.e_shnum; i++) {
        Elf64_Shdr s = section_header(f, &head, (Elf64_Word)i);
        if (s.sh_type == SHT_RELA && (s.sh_flags & SHF_ALLOC)) read_copies(f, &s);
    }
    for (int i = 0; i < head.e_shnum; i++) {
        Elf64_Shdr s = section_header(f, &head, (Elf64_Word)i);
        if (s.sh_type == SHT_DYNSYM) {
            Elf64_Shdr strings = section_header(f, &head, s.sh_link);
            read_dynamic(f, &s, &strings);
        }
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
        syms[nsyms] = (Sym){(uintptr_t)at, (uintptr_t)size, strdup(name)};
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

/* the function `at` lies in: within a symbol's size, or at the address of one without a size */
static Sym *function_of(uintptr_t at) {
    for (size_t i = 0; i < nsyms && syms[i].at <= at; i++)
        if (syms[i].size ? at < syms[i].at + syms[i].size : at == syms[i].at) return &syms[i];
    return NULL;
}
static const Shared *shared_at(uintptr_t at, uintptr_t end) {
    for (size_t i = 0; i < nshared; i++) if (shared[i].at >= at && shared[i].at < end) return &shared[i];
    return NULL;
}
/* is the page of `at` mapped? */
static int is_memory(uintptr_t at) {
    uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
#ifdef __linux__
    unsigned char in;
#else
    char in;
#endif
    return mincore((void *)(at / page * page), 1, &in) == 0;
}
/* is `at`, in a shared library, in its code? */
#ifdef __APPLE__
static int library_code(uintptr_t at, const Dl_info *info) {
    /* (a stand-in's name covers its own address alone: any other place in a library is told nothing of) */
    if ((uintptr_t)info->dli_saddr != at) return 0;
    const struct mach_header_64 *head = (const struct mach_header_64 *)info->dli_fbase;
    uintptr_t slide = 0;
    /* (its variables are named as its functions are: the section tells them apart, past where __TEXT was loaded) */
    for (int pass = 0; pass < 2; pass++) {
        const char *p = (const char *)(head + 1);
        for (uint32_t i = 0; i < head->ncmds; i++) {
            const struct load_command *lc = (const struct load_command *)p;
            p += lc->cmdsize;
            if (lc->cmd != LC_SEGMENT_64) continue;
            const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
            if (!pass) {
                if (!strcmp(seg->segname, SEG_TEXT)) slide = (uintptr_t)head - (uintptr_t)seg->vmaddr;
                continue;
            }
            const struct section_64 *s = (const struct section_64 *)(seg + 1);
            for (uint32_t j = 0; j < seg->nsects; j++)
                if (at - slide >= s[j].addr && at - slide < s[j].addr + s[j].size)
                    return (s[j].flags & (S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS)) != 0;
        }
    }
    return 0;
}
#else
#include <link.h>
static int segment_code(struct dl_phdr_info *in, size_t size, void *ctx) {
    (void)size;
    uintptr_t at = *(uintptr_t *)ctx;
    for (int i = 0; i < in->dlpi_phnum; i++) {
        const ElfW(Phdr) *h = &in->dlpi_phdr[i];
        if (h->p_type == PT_LOAD && at - in->dlpi_addr >= h->p_vaddr && at - in->dlpi_addr < h->p_vaddr + h->p_memsz)
            return (h->p_flags & PF_X) ? 2 : 1;
    }
    return 0;
}
static int library_code(uintptr_t at, const Dl_info *info) {
    return (uintptr_t)info->dli_saddr == at && dl_iterate_phdr(segment_code, &at) == 2;
}
#endif

/* The C name of a symbol nm lists: Mach-O puts an underscore ahead of it, which dladdr's answer is without. */
static const char *c_name(const char *name) {
#ifdef __APPLE__
    return name + (name[0] == '_');
#else
    return name;
#endif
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
        const uintptr_t end = work[w].end;
        const Shared *copied = shared_at(work[w].at, end);
        if (copied) { printf("d %s\n", copied->name); continue; }
        for (uintptr_t p = work[w].at; p + sizeof(uintptr_t) <= end; p++) {
            uintptr_t value;
            memcpy(&value, (const void *)(p + slide), sizeof value);
            const Sect *in = value ? section_of(value - slide) : NULL;
            if (in && !in->code) { add_object(value - slide, in); continue; }
            if (in) {
                const Sym *sym = function_of(value - slide);
                const Shared *entry = shared_at(value - slide, value - slide + 1);
                if (sym) printf("f %s\n", c_name(sym->name));
                else if (entry) printf("f %s\n", entry->name);
                else puts("?");
            }
            else if (value && dladdr((void *)value, &info) && info.dli_fbase != own.dli_fbase) {
                if (!info.dli_sname) puts("?");
                else printf("%c %s\n", library_code(value, &info) ? 'f' : 'd', info.dli_sname);
            }
            else if (value && is_memory(value)) puts("?");
        }
    }
    return 0;
}
