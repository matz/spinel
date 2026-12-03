/* The parse errors of a file as CRuby with Prism prints them: a
 * `file:line: syntax errors found` line, then the source lines around each
 * error with a line-number gutter, `>` on an error's line and a `^~~~`
 * underline under its location with the message beside it (included into
 * spinel_parse.c, which reports a file's errors with it).
 *
 * sp_errors_format_path() follows pm_errors_format() of Prism 2.x
 * (include/prism/errors_format.h), the file named by the caller instead of
 * by the parser's path, so that when the vendored Prism moves to 2.x this
 * file can be deleted and the call made to pm_errors_format() instead. One difference stays on our side: the same
 * message at the same location, which Prism records more than once for some
 * inputs (`x = (1 +` says "assuming it is closing the parent top level
 * context" twice), is shown once.
 *
 * It reads the parser's own NUL-terminated text, newline list and error
 * list; it allocates only the sorted copy of the error list. */

#include <inttypes.h>
#if defined(_WIN32)
#include <io.h>
#define sp_err_isatty _isatty
#define sp_err_fileno _fileno
#else
#define sp_err_isatty isatty
#define sp_err_fileno fileno
#endif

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

/* Color only on a terminal, and not when NO_COLOR is set or TERM=dumb. */
static sp_errors_format_type_t sp_stderr_errors_format_type(void) {
  const char *no_color = getenv("NO_COLOR");
  if (no_color && no_color[0] != '\0') return SP_ERRORS_FORMAT_PLAIN;
  const char *term = getenv("TERM");
  if (term && strcmp(term, "dumb") == 0) return SP_ERRORS_FORMAT_PLAIN;
  if (!sp_err_isatty(sp_err_fileno(stderr))) return SP_ERRORS_FORMAT_PLAIN;
  return SP_ERRORS_FORMAT_COLOR;
}

/* The last line that may be shown: not the empty line after a final '\n',
   and not past the `__END__` line, so a DATA payload is never printed. */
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

/* Is every shown line in [from_line, to_line] valid UTF-8? */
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

/* By line, then column; at the same place the later error first, as
   Prism orders them. */
static int sp_rich_error_compare(const void *a, const void *b) {
  const sp_rich_error_t *l = (const sp_rich_error_t *)a;
  const sp_rich_error_t *r = (const sp_rich_error_t *)b;
  if (l->line != r->line) return l->line < r->line ? -1 : 1;
  if (l->column_start != r->column_start) return l->column_start < r->column_start ? -1 : 1;
  if (l->idx != r->idx) return l->idx < r->idx ? 1 : -1;
  return 0;
}

/* Is errs[i] the same message at the same location as one of the errors
   before it at its line and column (the sorted list keeps them together)? */
static bool sp_rich_error_repeats(const sp_rich_error_t *errs, size_t i) {
  const pm_diagnostic_t *d = errs[i].diagnostic;
  for (size_t j = i; j-- > 0; ) {
    if (errs[j].line != errs[i].line || errs[j].column_start != errs[i].column_start) break;
    const pm_diagnostic_t *e = errs[j].diagnostic;
    if (e->location.start == d->location.start && e->location.end == d->location.end &&
        e->message && d->message && strcmp(e->message, d->message) == 0)
      return true;
  }
  return false;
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
  }
  else {
    snprintf(fmt->number_prefix, sizeof fmt->number_prefix, "%%%d" PRIi32 " | ", width);
    snprintf(fmt->blank_prefix, sizeof fmt->blank_prefix, "%*s | ", width, "");
  }

  int tildes = width + 4;
  if (tildes > 20) tildes = 20;
  char tilde_buf[24];
  memset(tilde_buf, '~', (size_t)tildes);
  tilde_buf[tildes] = '\0';
  if (styled)
    snprintf(fmt->divider, sizeof fmt->divider, SP_ERR_COLOR_GRAY "  %s" SP_ERR_COLOR_RESET "\n", tilde_buf);
  else
    snprintf(fmt->divider, sizeof fmt->divider, "  %s\n", tilde_buf);

  fmt->blank_prefix_length = strlen(fmt->blank_prefix);
  fmt->divider_length = strlen(fmt->divider);
}

static size_t sp_err_char_width(const pm_parser_t *parser, const uint8_t *cursor, ptrdiff_t rem) {
  if (rem <= 0) return 0;
  if (parser->encoding && parser->encoding->char_width)
    return parser->encoding->char_width(cursor, rem);
  return pm_encoding_utf_8_char_width(cursor, rem);
}

/* The width a character takes when shown: a control character is shown
   escaped (\xHH, or \u00HH for a C1 one). */
static size_t sp_err_escaped_width(const uint8_t *cur, size_t cw) {
  if (cw == 1 && (*cur < 0x20 || *cur == 0x7F) && *cur != '\t') return 4;
  if (cw == 2 && cur[0] == 0xC2 && cur[1] >= 0x80 && cur[1] <= 0x9F) return 6;
  return 1;
}

static void sp_err_append_char(pm_buffer_t *buffer, const uint8_t *cur, size_t cw) {
  if (cw == 1 && (*cur < 0x20 || *cur == 0x7F) && *cur != '\t')
    pm_buffer_append_format(buffer, "\\x%02x", (unsigned)*cur);
  else if (cw == 2 && cur[0] == 0xC2 && cur[1] >= 0x80 && cur[1] <= 0x9F)
    pm_buffer_append_format(buffer, "\\u00%02x", (unsigned)cur[1]);
  else
    pm_buffer_append_bytes(buffer, cur, cw);
}

/* One source line after its gutter. A long line is cut, at a character
   boundary, SP_ERR_TRUNCATE bytes before column_start and after column_end
   (when they are given), the cut marked `...`; the shown window comes back
   in *win_start_out / *win_end_out. */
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
  }
  else {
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

/* The blocks of the sorted errors: two lines of context before and after,
   the lines between two errors no more than three lines apart, a `~~~~`
   divider where the gap is longer. */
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
    }
    else if (re->line - prev_line > 3) {
      pm_buffer_append_string(buffer, fmt.divider, fmt.divider_length);
      for (int32_t ctx = re->line - 2; ctx < re->line; ctx++) {
        pm_buffer_append_string(buffer, "  ", 2);
        sp_err_format_line(parser, buffer, fmt.number_prefix, ctx, 0, 0, NULL, NULL, NULL);
      }
      prev_line = re->line - 1;
      has_excerpt = false;
    }
    else {
      for (int32_t ctx = prev_line + 1; ctx < re->line; ctx++) {
        pm_buffer_append_string(buffer, "  ", 2);
        sp_err_format_line(parser, buffer, fmt.number_prefix, ctx, 0, 0, NULL, NULL, NULL);
      }
      if (re->line != prev_line) has_excerpt = false;
    }

    /* an error on the line just shown shares it when it falls inside the
       shown window */
    bool share = has_excerpt && re->line == prev_line &&
                 re->column_start >= win_start && re->column_end <= win_end;
    if (!share) {
      pm_buffer_append_string(buffer, "> ", 2);
      sp_err_format_line(parser, buffer, fmt.number_prefix, re->line,
                         re->column_start, re->column_end,
                         &win_start, &win_end, &win_trunc_start);
      has_excerpt = true;
    }

    /* the underline */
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
      }
      else {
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
      }
      else if (cur < line_vis_end) {
        size_t cw = sp_err_char_width(parser, cur, line_vis_end - cur);
        if (cw == 0) cw = 1;
        size_t dw = sp_err_escaped_width(cur, cw);
        for (size_t k = 0; k < dw; k++) pm_buffer_append_byte(buffer, ' ');
        col += cw;
      }
      else {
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
    if (ftype != SP_ERRORS_FORMAT_PLAIN)
      pm_buffer_append_string(buffer, SP_ERR_COLOR_RESET, sizeof(SP_ERR_COLOR_RESET) - 1);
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

/* An error's line and its columns on that line; one that runs onto later
   lines is underlined to the end of its first. */
static void sp_rich_error_init(const pm_parser_t *parser, sp_rich_error_t *re,
                               const pm_diagnostic_t *diag) {
  const pm_newline_list_t *nl = &parser->newline_list;
  pm_line_column_t slc = pm_newline_list_line_column(nl, diag->location.start, parser->start_line);
  pm_line_column_t elc = pm_newline_list_line_column(nl, diag->location.end, parser->start_line);

  uint32_t col_end;
  if (slc.line == elc.line) {
    col_end = elc.column;
  }
  else {
    size_t idx = (size_t)(slc.line - parser->start_line);
    if (idx + 1 < nl->size) {
      size_t span = nl->offsets[idx + 1] - nl->offsets[idx];
      col_end = span > 0 ? (uint32_t)(span - 1) : slc.column;
    }
    else {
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

/* The parser's errors into `buffer`, the file named `filepath`. Lines that
   are not valid UTF-8 are not shown: each error is then one
   `file:line:column: message` line. Answers the level of the errors. */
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
        pm_buffer_append_format(buffer, "%.*s:%" PRIi32 ": %s\n", (int)filepath_length, filepath, ln, d->message);
        if (sp_err_lines_are_utf8(parser, ln - 2, ln + 2)) {
          sp_rich_error_init(parser, errs, d);
          sp_rich_errors_format(parser, buffer, format_type, 1, errs, false);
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

  qsort(errs, nsyntax, sizeof(sp_rich_error_t), sp_rich_error_compare);

  /* the same message at the same location once */
  size_t nshown = 0;
  for (size_t i = 0; i < nsyntax; i++) {
    if (sp_rich_error_repeats(errs, i)) continue;
    errs[nshown++] = errs[i];
  }
  nsyntax = nshown;

  /* the header names the first error in the order Prism found them */
  int32_t first_found = errs[0].line;
  size_t first_idx = errs[0].idx;
  for (size_t i = 1; i < nsyntax; i++)
    if (errs[i].idx < first_idx) { first_idx = errs[i].idx; first_found = errs[i].line; }
  pm_buffer_append_format(buffer, "%.*s:%" PRIi32 ": syntax error%s found\n",
                          (int)filepath_length, filepath, first_found,
                          nsyntax > 1 ? "s" : "");

  /* each shown line is checked for UTF-8 once: the ranges of nearby errors
     are merged first */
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
    }
    else {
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
  }
  else {
    for (size_t idx = 0; idx < nsyntax; idx++) {
      pm_buffer_append_format(buffer, "%.*s:%" PRIi32 ":%" PRIu32 ": %s\n",
                              (int)filepath_length, filepath, errs[idx].line,
                              errs[idx].column_start + 1, errs[idx].diagnostic->message);
    }
  }

  free(errs);
  return PM_ERROR_LEVEL_SYNTAX;
}
