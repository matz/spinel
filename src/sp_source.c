/*
 * sp_source.c - Prism 2.x-compatible source mapping, checksum, and rich parse
 * error formatting helpers for Spinel (included by src/spinel_parse.c).
 *
 * The three public surfaces intentionally mirror Prism 2.0/2.1's C API so
 * they can be swapped to libprism directly once PRISM_VERSION moves to 2.x:
 *
 *   sp_source_t / sp_source_mapped_new()   -> pm_source_t / pm_source_mapped_new()
 *   sp_parser_checksum()                   -> pm_parser_checksum()
 *   sp_errors_format()                     -> pm_errors_format()
 */

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <io.h>
#include <windows.h>
#define sp_isatty _isatty
#define sp_fileno _fileno
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#define SP_HAS_POSIX_MMAP 1
#define sp_isatty isatty
#define sp_fileno fileno
#endif

/* =========================================================================
 * 1. sp_source_t — mirrors Prism 2.1's include/prism/source.h
 * ========================================================================= */

typedef enum {
  SP_SOURCE_INIT_SUCCESS = 0,
  SP_SOURCE_INIT_ERROR_GENERIC = 1,
  SP_SOURCE_INIT_ERROR_DIRECTORY = 2,
  SP_SOURCE_INIT_ERROR_NON_REGULAR = 3
} sp_source_init_result_t;

typedef enum {
  SP_SOURCE_CONSTANT = 0,
  SP_SOURCE_SHARED = 1,
  SP_SOURCE_OWNED = 2,
  SP_SOURCE_MAPPED = 3
} sp_source_type_t;

typedef struct sp_source_t {
  const uint8_t *source;
  size_t length;
  sp_source_type_t type;
} sp_source_t;

#if defined(__GNUC__) || defined(__clang__)
#define SP_SOURCE_UNUSED __attribute__((unused))
#else
#define SP_SOURCE_UNUSED
#endif

static const uint8_t *sp_empty_source(void) {
  return (const uint8_t *)"";
}

static sp_source_t *sp_source_alloc(const uint8_t *data, size_t length, sp_source_type_t type) {
  sp_source_t *s = (sp_source_t *)malloc(sizeof(sp_source_t));
  if (!s) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  s->source = data;
  s->length = length;
  s->type = type;
  return s;
}

static SP_SOURCE_UNUSED sp_source_t *sp_source_constant_new(const uint8_t *data, size_t length) {
  return sp_source_alloc(data, length, SP_SOURCE_CONSTANT);
}

static SP_SOURCE_UNUSED sp_source_t *sp_source_shared_new(const uint8_t *data, size_t length) {
  return sp_source_alloc(data, length, SP_SOURCE_SHARED);
}

static sp_source_t *sp_source_owned_new(uint8_t *data, size_t length) {
  return sp_source_alloc(data, length, SP_SOURCE_OWNED);
}

static const uint8_t *sp_source_source(const sp_source_t *source) {
  return source ? source->source : NULL;
}

static size_t sp_source_length(const sp_source_t *source) {
  return source ? source->length : 0;
}

static void sp_source_free(sp_source_t *source) {
  if (!source) return;
  switch (source->type) {
    case SP_SOURCE_CONSTANT:
    case SP_SOURCE_SHARED:
      break;
    case SP_SOURCE_OWNED:
      free((void *)source->source);
      break;
    case SP_SOURCE_MAPPED:
      if (source->source && source->length > 0) {
#if defined(_WIN32)
        UnmapViewOfFile((LPCVOID)source->source);
#elif defined(SP_HAS_POSIX_MMAP)
        munmap((void *)source->source, source->length);
#endif
      }
      break;
  }
  free(source);
}

#if defined(_WIN32)
typedef struct {
  WCHAR *path;
  HANDLE file;
} sp_win_file_t;

static sp_source_init_result_t sp_win_file_open(sp_win_file_t *h, const char *filepath) {
  int wlen = MultiByteToWideChar(CP_UTF8, 0, filepath, -1, NULL, 0);
  if (wlen <= 0) return SP_SOURCE_INIT_ERROR_GENERIC;
  h->path = (WCHAR *)malloc(sizeof(WCHAR) * (size_t)wlen);
  if (!h->path || MultiByteToWideChar(CP_UTF8, 0, filepath, -1, h->path, wlen) == 0) {
    free(h->path);
    h->path = NULL;
    return SP_SOURCE_INIT_ERROR_GENERIC;
  }
  h->file = CreateFileW(h->path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_READONLY, NULL);
  if (h->file == INVALID_HANDLE_VALUE) {
    sp_source_init_result_t res = SP_SOURCE_INIT_ERROR_GENERIC;
    if (GetLastError() == ERROR_ACCESS_DENIED) {
      DWORD attrs = GetFileAttributesW(h->path);
      if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))
        res = SP_SOURCE_INIT_ERROR_DIRECTORY;
    }
    free(h->path);
    h->path = NULL;
    return res;
  }
  return SP_SOURCE_INIT_SUCCESS;
}

static void sp_win_file_close(sp_win_file_t *h) {
  CloseHandle(h->file);
  free(h->path);
  h->path = NULL;
}

static sp_source_t *sp_win_read_handle(sp_win_file_t *h, size_t length, sp_source_init_result_t *result) {
  if (length == 0) {
    *result = SP_SOURCE_INIT_SUCCESS;
    return sp_source_alloc(sp_empty_source(), 0, SP_SOURCE_CONSTANT);
  }
  uint8_t *buf = (uint8_t *)malloc(length);
  if (!buf) {
    *result = SP_SOURCE_INIT_ERROR_GENERIC;
    return NULL;
  }
  size_t off = 0;
  while (off < length) {
    DWORD chunk = (length - off) > 0x7fffffffU ? 0x7fffffffU : (DWORD)(length - off);
    DWORD got = 0;
    if (!ReadFile(h->file, buf + off, chunk, &got, NULL) || got == 0) {
      free(buf);
      *result = SP_SOURCE_INIT_ERROR_GENERIC;
      return NULL;
    }
    off += got;
  }
  *result = SP_SOURCE_INIT_SUCCESS;
  return sp_source_alloc(buf, length, SP_SOURCE_OWNED);
}
#endif

#if !defined(_WIN32)
static sp_source_t *sp_source_read_fd_stream(int fd, sp_source_init_result_t *result) {
  size_t cap = 4096, len = 0;
  uint8_t *buf = (uint8_t *)malloc(cap);
  if (!buf) { *result = SP_SOURCE_INIT_ERROR_GENERIC; return NULL; }
  for (;;) {
    if (len == cap) {
      size_t ncap = cap * 2;
      uint8_t *nb = (uint8_t *)realloc(buf, ncap);
      if (!nb) { free(buf); *result = SP_SOURCE_INIT_ERROR_GENERIC; return NULL; }
      buf = nb; cap = ncap;
    }
    ssize_t got = read(fd, buf + len, cap - len);
    if (got < 0) {
      if (errno == EINTR) continue;
      free(buf); *result = SP_SOURCE_INIT_ERROR_GENERIC; return NULL;
    }
    if (got == 0) break;
    len += (size_t)got;
  }
  *result = SP_SOURCE_INIT_SUCCESS;
  if (len == 0) { free(buf); return sp_source_alloc(sp_empty_source(), 0, SP_SOURCE_CONSTANT); }
  return sp_source_alloc(buf, len, SP_SOURCE_OWNED);
}

static sp_source_t *sp_source_read_fd_regular(int fd, size_t length, sp_source_init_result_t *result) {
  if (length == 0) {
    *result = SP_SOURCE_INIT_SUCCESS;
    return sp_source_alloc(sp_empty_source(), 0, SP_SOURCE_CONSTANT);
  }
  uint8_t *buf = (uint8_t *)malloc(length);
  if (!buf) { *result = SP_SOURCE_INIT_ERROR_GENERIC; return NULL; }
  size_t off = 0;
  while (off < length) {
    ssize_t got = read(fd, buf + off, length - off);
    if (got < 0) {
      if (errno == EINTR) continue;
      free(buf); *result = SP_SOURCE_INIT_ERROR_GENERIC; return NULL;
    }
    if (got == 0) {
      /* Short read (file truncated while reading): fail cleanly (#763). */
      free(buf); *result = SP_SOURCE_INIT_ERROR_GENERIC; return NULL;
    }
    off += (size_t)got;
  }
  *result = SP_SOURCE_INIT_SUCCESS;
  return sp_source_alloc(buf, length, SP_SOURCE_OWNED);
}
#endif

static SP_SOURCE_UNUSED sp_source_t *sp_source_file_new(const char *filepath, sp_source_init_result_t *result) {
#if defined(_WIN32)
  sp_win_file_t h;
  *result = sp_win_file_open(&h, filepath);
  if (*result != SP_SOURCE_INIT_SUCCESS) return NULL;
  LARGE_INTEGER li;
  if (!GetFileSizeEx(h.file, &li) || li.QuadPart < 0) {
    sp_win_file_close(&h);
    *result = SP_SOURCE_INIT_ERROR_GENERIC;
    return NULL;
  }
  sp_source_t *src = sp_win_read_handle(&h, (size_t)li.QuadPart, result);
  sp_win_file_close(&h);
  return src;
#else
  int fd = open(filepath, O_RDONLY);
  if (fd == -1) {
    *result = SP_SOURCE_INIT_ERROR_GENERIC;
    return NULL;
  }
  struct stat sb;
  if (fstat(fd, &sb) == -1) {
    close(fd);
    *result = SP_SOURCE_INIT_ERROR_GENERIC;
    return NULL;
  }
  if (S_ISDIR(sb.st_mode)) {
    close(fd);
    *result = SP_SOURCE_INIT_ERROR_DIRECTORY;
    return NULL;
  }
  sp_source_t *src = !S_ISREG(sb.st_mode)
    ? sp_source_read_fd_stream(fd, result)
    : sp_source_read_fd_regular(fd, sb.st_size > 0 ? (size_t)sb.st_size : 0, result);
  close(fd);
  return src;
#endif
}

static SP_SOURCE_UNUSED sp_source_t *sp_source_mapped_new(const char *filepath, int open_flags, sp_source_init_result_t *result) {
#if defined(_WIN32)
  (void)open_flags;
  sp_win_file_t h;
  *result = sp_win_file_open(&h, filepath);
  if (*result != SP_SOURCE_INIT_SUCCESS) return NULL;
  LARGE_INTEGER li;
  if (!GetFileSizeEx(h.file, &li) || li.QuadPart < 0) {
    sp_win_file_close(&h);
    *result = SP_SOURCE_INIT_ERROR_GENERIC;
    return NULL;
  }
  if (li.QuadPart == 0) {
    sp_win_file_close(&h);
    *result = SP_SOURCE_INIT_SUCCESS;
    return sp_source_alloc(sp_empty_source(), 0, SP_SOURCE_CONSTANT);
  }
  size_t length = (size_t)li.QuadPart;
  HANDLE mapping = CreateFileMapping(h.file, NULL, PAGE_READONLY, 0, 0, NULL);
  if (mapping == NULL) {
    sp_source_t *src = sp_win_read_handle(&h, length, result);
    sp_win_file_close(&h);
    return src;
  }
  uint8_t *mapped = (uint8_t *)MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
  CloseHandle(mapping);
  if (mapped == NULL) {
    sp_source_t *src = sp_win_read_handle(&h, length, result);
    sp_win_file_close(&h);
    return src;
  }
  sp_win_file_close(&h);
  *result = SP_SOURCE_INIT_SUCCESS;
  return sp_source_alloc(mapped, length, SP_SOURCE_MAPPED);
#elif defined(SP_HAS_POSIX_MMAP)
  int fd = open(filepath, O_RDONLY | open_flags);
  if (fd == -1) {
    *result = SP_SOURCE_INIT_ERROR_GENERIC;
    return NULL;
  }
  struct stat sb;
  if (fstat(fd, &sb) == -1) {
    close(fd);
    *result = SP_SOURCE_INIT_ERROR_GENERIC;
    return NULL;
  }
  if (S_ISDIR(sb.st_mode)) {
    close(fd);
    *result = SP_SOURCE_INIT_ERROR_DIRECTORY;
    return NULL;
  }
  if (!S_ISREG(sb.st_mode)) {
    close(fd);
    *result = SP_SOURCE_INIT_ERROR_NON_REGULAR;
    return NULL;
  }
  if (sb.st_size <= 0) {
    close(fd);
    *result = SP_SOURCE_INIT_SUCCESS;
    return sp_source_alloc(sp_empty_source(), 0, SP_SOURCE_CONSTANT);
  }
  size_t size = (size_t)sb.st_size;
  void *mapped = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
  if (mapped == MAP_FAILED) {
    sp_source_t *src = sp_source_read_fd_regular(fd, size, result);
    close(fd);
    return src;
  }
  close(fd);
  *result = SP_SOURCE_INIT_SUCCESS;
  return sp_source_alloc((const uint8_t *)mapped, size, SP_SOURCE_MAPPED);
#else
  (void)open_flags;
  return sp_source_file_new(filepath, result);
#endif
}

/* Open a source file with mmap when possible, falling back to streaming read on
   the SAME file descriptor for non-regular files (pipes / FIFOs / process
   substitution) so single-open streams are never reopened. */
static sp_source_t *sp_source_open_file(const char *filepath) {
  sp_source_init_result_t res = SP_SOURCE_INIT_ERROR_GENERIC;
#if defined(SP_HAS_POSIX_MMAP)
  int fd = open(filepath, O_RDONLY);
  if (fd == -1) return NULL;
  struct stat sb;
  if (fstat(fd, &sb) == -1 || S_ISDIR(sb.st_mode)) {
    close(fd);
    return NULL;
  }
  if (!S_ISREG(sb.st_mode)) {
    sp_source_t *src = sp_source_read_fd_stream(fd, &res);
    close(fd);
    return src;
  }
  if (sb.st_size <= 0) {
    close(fd);
    return sp_source_alloc(sp_empty_source(), 0, SP_SOURCE_CONSTANT);
  }
  size_t size = (size_t)sb.st_size;
  void *mapped = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
  if (mapped == MAP_FAILED) {
    sp_source_t *src = sp_source_read_fd_regular(fd, size, &res);
    close(fd);
    return src;
  }
  close(fd);
  return sp_source_alloc((const uint8_t *)mapped, size, SP_SOURCE_MAPPED);
#else
  sp_source_t *src = sp_source_mapped_new(filepath, 0, &res);
  if (src) return src;
  if (res == SP_SOURCE_INIT_ERROR_NON_REGULAR)
    return sp_source_file_new(filepath, &res);
  return NULL;
#endif
}

/* =========================================================================
 * 2. sp_parser_checksum() — mirrors Prism 2.1's pm_parser_checksum()
 * ========================================================================= */

/* 64-bit FNV-1a over raw source bytes.
   NOTE: Prism 2.1's pm_parser_checksum() uses XXH3 over the same byte range,
   so switching to pm_parser_checksum() during the Prism 2.x upgrade will
   produce different checksum values for unchanged source. Any future consumer
   that persists these checksums across upgrades must version or invalidate
   its cache key accordingly. */
static uint64_t sp_bytes_checksum(const uint8_t *data, size_t len) {
  uint64_t h = UINT64_C(14695981039346656037);
  for (size_t i = 0; i < len; i++) {
    h ^= (uint64_t)data[i];
    h *= UINT64_C(1099511628211);
  }
  return h;
}

/* Matches Prism 2.1's pm_parser_checksum() boundary: hashes source up to the
   end of the __END__ marker line (excluding the trailing DATA payload). */
static uint64_t sp_parser_checksum(const pm_parser_t *parser) {
  const uint8_t *end = parser->end;
  if (parser->data_loc.start != NULL) {
    const uint8_t *cursor = parser->data_loc.start;
    const uint8_t *newline = (const uint8_t *)memchr(cursor, '\n', (size_t)(end - cursor));
    if (newline != NULL) end = newline + 1;
  }
  return sp_bytes_checksum(parser->start, (size_t)(end - parser->start));
}

/* =========================================================================
 * 3. sp_errors_format() — mirrors Prism 2.1's include/prism/errors_format.h
 * ========================================================================= */

typedef enum {
  SP_ERRORS_FORMAT_PLAIN = 1,
  SP_ERRORS_FORMAT_STYLE = 2,
  SP_ERRORS_FORMAT_COLOR = 3
} sp_errors_format_type_t;

#define SP_ERR_COLOR_BOLD  "\033[1m"
#define SP_ERR_COLOR_GRAY  "\033[2m"
#define SP_ERR_COLOR_RED   "\033[1;31m"
#define SP_ERR_COLOR_RESET "\033[m"
#define SP_ERR_TRUNCATE    30

static sp_errors_format_type_t sp_stderr_errors_format_type(void) {
  const char *no_color = getenv("NO_COLOR");
  if (no_color && no_color[0] != '\0') return SP_ERRORS_FORMAT_PLAIN;
  const char *term = getenv("TERM");
  if (term && strcmp(term, "dumb") == 0) return SP_ERRORS_FORMAT_PLAIN;
  if (!sp_isatty(sp_fileno(stderr))) return SP_ERRORS_FORMAT_PLAIN;
  return SP_ERRORS_FORMAT_COLOR;
}

/* Highest code line (inclusive) eligible for diagnostic display: excludes an
   empty trailing line after a final '\n' and caps at the `__END__` line so
   DATA payloads are never printed into stderr diagnostics. */
static int32_t sp_err_max_code_line(const pm_parser_t *parser) {
  const pm_newline_list_t *nl = &parser->newline_list;
  if (!nl->size) return parser->start_line;
  int32_t max_line = (int32_t)nl->size + parser->start_line - 1;
  if (max_line > parser->start_line &&
      (parser->start + nl->offsets[nl->size - 1]) == parser->end) {
    max_line--;
  }
  if (parser->data_loc.start != NULL) {
    int32_t data_line = pm_newline_list_line(nl, parser->data_loc.start, parser->start_line);
    if (data_line < max_line) max_line = data_line;
  }
  return max_line;
}

/* Check that every displayed source line in [from_line, to_line] (clamped to
   [parser->start_line, max_code_line]) is valid UTF-8. */
static bool sp_err_lines_are_utf8(const pm_parser_t *parser, int32_t from_line, int32_t to_line) {
  const pm_newline_list_t *nl = &parser->newline_list;
  if (!nl->size) return false;
  int32_t max_line = sp_err_max_code_line(parser);
  if (from_line < parser->start_line) from_line = parser->start_line;
  if (to_line > max_line) to_line = max_line;
  if (from_line > to_line) return true;

  size_t sidx = (size_t)(from_line - parser->start_line);
  size_t eidx = (size_t)(to_line - parser->start_line);
  if (sidx >= nl->size) sidx = nl->size - 1;
  if (eidx >= nl->size) eidx = nl->size - 1;

  const uint8_t *cursor = parser->start + nl->offsets[sidx];
  const uint8_t *end;
  if (eidx + 1 < nl->size) {
    end = parser->start + nl->offsets[eidx + 1];
  } else {
    const uint8_t *eline = parser->start + nl->offsets[eidx];
    const uint8_t *eol = (const uint8_t *)memchr(eline, '\n', (size_t)(parser->end - eline));
    end = eol ? eol + 1 : parser->end;
  }
  while (cursor < end) {
    size_t w = pm_encoding_utf_8_char_width(cursor, end - cursor);
    if (w == 0) return false;
    cursor += w;
  }
  return true;
}

typedef struct {
  const pm_diagnostic_t *diagnostic;
  int32_t line;
  uint32_t column_start;
  uint32_t column_end;
  size_t idx;
} sp_rich_error_t;

static int sp_rich_error_compare(const void *a, const void *b) {
  const sp_rich_error_t *l = (const sp_rich_error_t *)a;
  const sp_rich_error_t *r = (const sp_rich_error_t *)b;
  if (l->line != r->line) return l->line < r->line ? -1 : 1;
  if (l->column_start != r->column_start) return l->column_start < r->column_start ? -1 : 1;
  if (l->idx != r->idx) return l->idx < r->idx ? 1 : -1;
  return 0;
}

typedef struct {
  char number_prefix[32];
  char blank_prefix[48];
  char divider[48];
  size_t blank_prefix_length;
  size_t divider_length;
} sp_err_line_format_t;

static int sp_err_line_digits(int32_t line) {
  int64_t v = (int64_t)line;
  int w = 1;
  if (v < 0) { w++; v = -v; }
  while (v >= 10) { w++; v /= 10; }
  return w;
}

static void sp_err_line_format_init(sp_err_line_format_t *fmt, sp_errors_format_type_t ftype,
                                    int32_t first_line, int32_t last_line) {
  int w1 = sp_err_line_digits(first_line);
  int w2 = sp_err_line_digits(last_line);
  int width = w1 > w2 ? w1 : w2;
  if (width > 16) width = 16;
  bool styled = ftype > SP_ERRORS_FORMAT_PLAIN;

  if (styled) {
    snprintf(fmt->number_prefix, sizeof fmt->number_prefix,
             SP_ERR_COLOR_GRAY "%%%d" PRIi32 " | " SP_ERR_COLOR_RESET, width);
    snprintf(fmt->blank_prefix, sizeof fmt->blank_prefix,
             SP_ERR_COLOR_GRAY "%*s | " SP_ERR_COLOR_RESET, width, "");
  } else {
    snprintf(fmt->number_prefix, sizeof fmt->number_prefix, "%%%d" PRIi32 " | ", width);
    snprintf(fmt->blank_prefix, sizeof fmt->blank_prefix, "%*s | ", width, "");
  }

  int tildes = width + 4;
  if (tildes > 20) tildes = 20;
  char tilde_buf[24];
  memset(tilde_buf, '~', (size_t)tildes);
  tilde_buf[tildes] = '\0';
  if (styled) {
    snprintf(fmt->divider, sizeof fmt->divider, SP_ERR_COLOR_GRAY "  %s" SP_ERR_COLOR_RESET "\n", tilde_buf);
  } else {
    snprintf(fmt->divider, sizeof fmt->divider, "  %s\n", tilde_buf);
  }

  fmt->blank_prefix_length = strlen(fmt->blank_prefix);
  fmt->divider_length = strlen(fmt->divider);
}

static size_t sp_err_char_width(const pm_parser_t *parser, const uint8_t *cursor, ptrdiff_t rem) {
  if (rem <= 0) return 0;
  if (parser->encoding && parser->encoding->char_width)
    return parser->encoding->char_width(cursor, rem);
  return pm_encoding_utf_8_char_width(cursor, rem);
}

static size_t sp_err_escaped_width(const uint8_t *cur, size_t cw) {
  if (cw == 1 && (*cur < 0x20 || *cur == 0x7F) && *cur != '\t') return 4; /* \xHH */
  if (cw == 2 && cur[0] == 0xC2 && cur[1] >= 0x80 && cur[1] <= 0x9F) return 6; /* \u00HH */
  return 1;
}

static void sp_err_append_char(pm_buffer_t *buffer, const uint8_t *cur, size_t cw) {
  if (cw == 1 && (*cur < 0x20 || *cur == 0x7F) && *cur != '\t') {
    pm_buffer_append_format(buffer, "\\x%02x", (unsigned)*cur);
  } else if (cw == 2 && cur[0] == 0xC2 && cur[1] >= 0x80 && cur[1] <= 0x9F) {
    pm_buffer_append_format(buffer, "\\u00%02x", (unsigned)cur[1]);
  } else {
    pm_buffer_append_bytes(buffer, cur, cw);
  }
}

static void sp_err_format_line(const pm_parser_t *parser, pm_buffer_t *buffer,
                               const char *number_prefix, int32_t line,
                               uint32_t column_start, uint32_t column_end,
                               size_t *win_start_out, size_t *win_end_out,
                               bool *win_trunc_start_out) {
  int32_t delta = line - parser->start_line;
  if (delta < 0 || (size_t)delta >= parser->newline_list.size) return;
  size_t index = (size_t)delta;

  const uint8_t *line_start = parser->start + parser->newline_list.offsets[index];
  const uint8_t *start = line_start;
  const uint8_t *end;
  if (index + 1 < parser->newline_list.size) {
    end = parser->start + parser->newline_list.offsets[index + 1];
  } else {
    const uint8_t *eol = (const uint8_t *)memchr(start, '\n', (size_t)(parser->end - start));
    end = eol ? eol + 1 : parser->end;
  }

  pm_buffer_append_format(buffer, number_prefix, line);

  bool truncate_end = false;
  if (column_end != 0 && (end - start) - (ptrdiff_t)column_end >= SP_ERR_TRUNCATE) {
    const uint8_t *cand = start + column_end + SP_ERR_TRUNCATE;
    for (const uint8_t *cur = start; cur < cand; ) {
      size_t cw = sp_err_char_width(parser, cur, parser->end - cur);
      if (cw == 0) break;
      if (cur + cw > cand) { cand = cur; break; }
      cur += cw;
    }
    end = cand;
    truncate_end = true;
  }

  bool truncate_start = false;
  if (column_start > SP_ERR_TRUNCATE) {
    const uint8_t *cand = start + (column_start - SP_ERR_TRUNCATE);
    for (const uint8_t *cur = start; cur < cand; ) {
      size_t cw = sp_err_char_width(parser, cur, parser->end - cur);
      if (cw == 0) break;
      if (cur + cw > cand) { cand = cur; break; }
      cur += cw;
    }
    start = cand;
    truncate_start = true;
    pm_buffer_append_string(buffer, "...", 3);
  }

  if (!truncate_end) {
    if (end > start && end[-1] == '\n') end--;
    if (end > start && end[-1] == '\r') end--;
  }
  for (const uint8_t *cur = start; cur < end; ) {
    size_t cw = sp_err_char_width(parser, cur, end - cur);
    if (cw == 0) cw = 1;
    sp_err_append_char(buffer, cur, cw);
    cur += cw;
  }
  if (truncate_end) pm_buffer_append_string(buffer, "...", 3);
  pm_buffer_append_byte(buffer, '\n');

  if (win_start_out) *win_start_out = (size_t)(start - line_start);
  if (win_end_out) *win_end_out = truncate_end ? (size_t)(end - line_start) : SIZE_MAX;
  if (win_trunc_start_out) *win_trunc_start_out = truncate_start;
}

static void sp_rich_errors_format(const pm_parser_t *parser, pm_buffer_t *buffer,
                                  sp_errors_format_type_t ftype, size_t nerrors,
                                  const sp_rich_error_t *errs, bool inline_messages) {
  int32_t first_line = errs[0].line - 2;
  if (first_line < parser->start_line) first_line = parser->start_line;
  int32_t max_code_line = sp_err_max_code_line(parser);
  int32_t last_line = errs[nerrors - 1].line + 2;
  if (last_line > max_code_line) last_line = max_code_line;

  sp_err_line_format_t fmt;
  sp_err_line_format_init(&fmt, ftype, first_line, last_line);

  int32_t prev_line = 0;
  size_t win_start = 0, win_end = 0;
  bool win_trunc_start = false;
  bool has_excerpt = false;

  for (size_t idx = 0; idx < nerrors; idx++) {
    const sp_rich_error_t *re = &errs[idx];
    if (idx == 0) {
      int32_t ctx = re->line - 2;
      if (ctx < parser->start_line) ctx = parser->start_line;
      for (; ctx < re->line; ctx++) {
        pm_buffer_append_string(buffer, "  ", 2);
        sp_err_format_line(parser, buffer, fmt.number_prefix, ctx, 0, 0, NULL, NULL, NULL);
      }
      prev_line = re->line - 1;
      has_excerpt = false;
    } else if (re->line - prev_line > 3) {
      pm_buffer_append_string(buffer, fmt.divider, fmt.divider_length);
      for (int32_t ctx = re->line - 2; ctx < re->line; ctx++) {
        pm_buffer_append_string(buffer, "  ", 2);
        sp_err_format_line(parser, buffer, fmt.number_prefix, ctx, 0, 0, NULL, NULL, NULL);
      }
      prev_line = re->line - 1;
      has_excerpt = false;
    } else {
      for (int32_t ctx = prev_line + 1; ctx < re->line; ctx++) {
        pm_buffer_append_string(buffer, "  ", 2);
        sp_err_format_line(parser, buffer, fmt.number_prefix, ctx, 0, 0, NULL, NULL, NULL);
      }
      if (re->line != prev_line) has_excerpt = false;
    }

    /* Share a same-line excerpt only when this error fits inside the printed window. */
    bool share = has_excerpt && re->line == prev_line &&
                 re->column_start >= win_start && re->column_end <= win_end;
    if (!share) {
      pm_buffer_append_string(buffer, "> ", 2);
      sp_err_format_line(parser, buffer, fmt.number_prefix, re->line,
                         re->column_start, re->column_end,
                         &win_start, &win_end, &win_trunc_start);
      has_excerpt = true;
    }

    /* Caret / underline row */
    pm_buffer_append_string(buffer, "  ", 2);
    pm_buffer_append_string(buffer, fmt.blank_prefix, fmt.blank_prefix_length);

    int32_t delta = re->line - parser->start_line;
    const uint8_t *line_start = parser->start;
    const uint8_t *line_vis_end = parser->start;
    if (delta >= 0 && (size_t)delta < parser->newline_list.size) {
      size_t lidx = (size_t)delta;
      line_start = parser->start + parser->newline_list.offsets[lidx];
      if (lidx + 1 < parser->newline_list.size) {
        line_vis_end = parser->start + parser->newline_list.offsets[lidx + 1];
      } else {
        const uint8_t *eol = (const uint8_t *)memchr(line_start, '\n', (size_t)(parser->end - line_start));
        line_vis_end = eol ? eol + 1 : parser->end;
      }
      if (line_vis_end > line_start && line_vis_end[-1] == '\n') line_vis_end--;
      if (line_vis_end > line_start && line_vis_end[-1] == '\r') line_vis_end--;
    }
    size_t col = win_start;
    if (win_trunc_start) pm_buffer_append_string(buffer, "   ", 3);
    while (col < re->column_start) {
      const uint8_t *cur = line_start + col;
      if (cur < line_vis_end && *cur == '\t') {
        pm_buffer_append_byte(buffer, '\t');
        col++;
      } else if (cur < line_vis_end) {
        size_t cw = sp_err_char_width(parser, cur, line_vis_end - cur);
        if (cw == 0) cw = 1;
        size_t dw = sp_err_escaped_width(cur, cw);
        for (size_t k = 0; k < dw; k++) pm_buffer_append_byte(buffer, ' ');
        col += cw;
      } else {
        pm_buffer_append_byte(buffer, ' ');
        col++;
      }
    }

    switch (ftype) {
      case SP_ERRORS_FORMAT_PLAIN:
        pm_buffer_append_byte(buffer, '^');
        break;
      case SP_ERRORS_FORMAT_STYLE:
        pm_buffer_append_string(buffer, SP_ERR_COLOR_BOLD "^", sizeof(SP_ERR_COLOR_BOLD));
        break;
      case SP_ERRORS_FORMAT_COLOR:
        pm_buffer_append_string(buffer, SP_ERR_COLOR_RED "^", sizeof(SP_ERR_COLOR_RED));
        break;
    }

    {
      const uint8_t *cur = line_start + col;
      size_t cw = 1, dw = 1;
      if (cur < line_vis_end) {
        cw = sp_err_char_width(parser, cur, line_vis_end - cur);
        if (cw == 0) cw = 1;
        dw = sp_err_escaped_width(cur, cw);
      }
      for (size_t k = 1; k < dw; k++) pm_buffer_append_byte(buffer, '~');
      col += cw;
    }
    while (col < re->column_end) {
      const uint8_t *cur = line_start + col;
      size_t cw = 1, dw = 1;
      if (cur < line_vis_end) {
        cw = sp_err_char_width(parser, cur, line_vis_end - cur);
        if (cw == 0) cw = 1;
        dw = sp_err_escaped_width(cur, cw);
      }
      for (size_t k = 0; k < dw; k++) pm_buffer_append_byte(buffer, '~');
      col += cw;
    }
    if (ftype != SP_ERRORS_FORMAT_PLAIN) {
      pm_buffer_append_string(buffer, SP_ERR_COLOR_RESET, sizeof(SP_ERR_COLOR_RESET) - 1);
    }
    if (inline_messages && re->diagnostic->message) {
      pm_buffer_append_byte(buffer, ' ');
      pm_buffer_append_string(buffer, re->diagnostic->message, strlen(re->diagnostic->message));
    }
    pm_buffer_append_byte(buffer, '\n');

    prev_line = re->line;
    int32_t next_line = (idx == nerrors - 1) ? (max_code_line + 1) : errs[idx + 1].line;
    if (next_line > max_code_line + 1) next_line = max_code_line + 1;

    if (next_line - prev_line > 1) {
      pm_buffer_append_string(buffer, "  ", 2);
      sp_err_format_line(parser, buffer, fmt.number_prefix, ++prev_line, 0, 0, NULL, NULL, NULL);
      has_excerpt = false;
    }
    if (next_line - prev_line > 1) {
      pm_buffer_append_string(buffer, "  ", 2);
      sp_err_format_line(parser, buffer, fmt.number_prefix, ++prev_line, 0, 0, NULL, NULL, NULL);
      has_excerpt = false;
    }
  }
}

static void sp_rich_error_init(const pm_parser_t *parser, sp_rich_error_t *re,
                               const pm_diagnostic_t *diag) {
  const pm_newline_list_t *nl = &parser->newline_list;
  pm_line_column_t slc = pm_newline_list_line_column(nl, diag->location.start, parser->start_line);
  pm_line_column_t elc = pm_newline_list_line_column(nl, diag->location.end, parser->start_line);

  uint32_t col_end;
  if (slc.line == elc.line) {
    col_end = elc.column;
  } else {
    size_t idx = (size_t)(slc.line - parser->start_line);
    if (idx + 1 < nl->size) {
      size_t span = nl->offsets[idx + 1] - nl->offsets[idx];
      col_end = span > 0 ? (uint32_t)(span - 1) : slc.column;
    } else {
      const uint8_t *ls = parser->start + nl->offsets[idx];
      const uint8_t *eol = (const uint8_t *)memchr(ls, '\n', (size_t)(parser->end - ls));
      col_end = (uint32_t)((eol ? eol : parser->end) - ls);
    }
  }
  if (col_end <= slc.column) col_end = slc.column + 1;

  re->diagnostic = diag;
  re->line = slc.line;
  re->column_start = slc.column;
  re->column_end = col_end;
}

static pm_error_level_t sp_errors_format_path(const pm_parser_t *parser,
                                              const char *filepath, size_t filepath_length,
                                              pm_buffer_t *buffer,
                                              sp_errors_format_type_t format_type) {
  size_t nerrors = parser->error_list.size;
  if (nerrors == 0) return PM_ERROR_LEVEL_SYNTAX;

  sp_rich_error_t *errs = (sp_rich_error_t *)malloc(nerrors * sizeof(sp_rich_error_t));
  if (!errs) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }

  size_t nsyntax = 0;

  for (const pm_diagnostic_t *d = (const pm_diagnostic_t *)parser->error_list.head;
       d != NULL; d = (const pm_diagnostic_t *)d->node.next) {
    switch ((pm_error_level_t)d->level) {
      case PM_ERROR_LEVEL_SYNTAX:
        sp_rich_error_init(parser, &errs[nsyntax], d);
        errs[nsyntax].idx = nsyntax;
        nsyntax++;
        break;
      case PM_ERROR_LEVEL_ARGUMENT: {
        int32_t ln = pm_newline_list_line(&parser->newline_list, d->location.start, parser->start_line);
        pm_buffer_append_format(buffer, "%.*s:%" PRIi32 ": %s", (int)filepath_length, filepath, ln, d->message);
        if (sp_err_lines_are_utf8(parser, ln - 2, ln + 2)) {
          pm_buffer_append_byte(buffer, '\n');
          sp_rich_error_init(parser, errs, d);
          sp_rich_errors_format(parser, buffer, format_type, 1, errs, false);
        } else {
          pm_buffer_append_byte(buffer, '\n');
        }
        free(errs);
        return PM_ERROR_LEVEL_ARGUMENT;
      }
      case PM_ERROR_LEVEL_LOAD:
        pm_buffer_append_string(buffer, d->message, strlen(d->message));
        pm_buffer_append_byte(buffer, '\n');
        free(errs);
        return PM_ERROR_LEVEL_LOAD;
    }
  }

  if (nsyntax == 0) {
    free(errs);
    return PM_ERROR_LEVEL_SYNTAX;
  }

  pm_buffer_append_format(buffer, "%.*s:%" PRIi32 ": syntax error%s found\n",
                          (int)filepath_length, filepath, errs[0].line,
                          nsyntax > 1 ? "s" : "");

  qsort(errs, nsyntax, sizeof(sp_rich_error_t), sp_rich_error_compare);

  /* Merge displayed line ranges (including bridged context lines between nearby
     diagnostics) so each displayed source line is UTF-8 validated at most once. */
  bool is_utf8 = true;
  int32_t min_line = parser->start_line;
  int32_t max_line = sp_err_max_code_line(parser);
  int32_t range_start = errs[0].line - 2;
  int32_t range_end = errs[0].line + 2;
  if (range_start < min_line) range_start = min_line;
  if (range_end > max_line) range_end = max_line;
  for (size_t i = 1; i < nsyntax && is_utf8; i++) {
    int32_t s = errs[i].line - 2;
    int32_t e = errs[i].line + 2;
    if (s < min_line) s = min_line;
    if (e > max_line) e = max_line;
    if (s <= range_end + 1) {
      if (e > range_end) range_end = e;
    } else {
      if (!sp_err_lines_are_utf8(parser, range_start, range_end))
        is_utf8 = false;
      range_start = s;
      range_end = e;
    }
  }
  if (is_utf8 && !sp_err_lines_are_utf8(parser, range_start, range_end))
    is_utf8 = false;

  if (is_utf8) {
    sp_rich_errors_format(parser, buffer, format_type, nsyntax, errs, true);
  } else {
    for (size_t idx = 0; idx < nsyntax; idx++) {
      pm_buffer_append_format(buffer, "%.*s:%" PRIi32 ": %s\n",
                              (int)filepath_length, filepath, errs[idx].line,
                              errs[idx].diagnostic->message);
    }
  }

  free(errs);
  return PM_ERROR_LEVEL_SYNTAX;
}

static SP_SOURCE_UNUSED pm_error_level_t sp_errors_format(const pm_parser_t *parser, pm_buffer_t *buffer,
                                                          sp_errors_format_type_t format_type) {
  const char *fp = (const char *)pm_string_source(&parser->filepath);
  size_t fl = pm_string_length(&parser->filepath);
  if (!fp) { fp = ""; fl = 0; }
  return sp_errors_format_path(parser, fp, fl, buffer, format_type);
}
