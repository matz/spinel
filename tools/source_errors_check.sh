#!/bin/sh
# Prism 2.x-compatible source mapping (sp_source_mapped_new), per-file content
# checksum (sp_parser_checksum + NodeTable file_checksums), and rich parse
# error formatting (sp_errors_format).
SPINEL=${SPINEL:-bin/spinel}
CC=${CC:-cc}
CFLAGS=${CFLAGS:-}
LDFLAGS=${LDFLAGS:-}
PRISM_INC=${PRISM_INC:-vendor/prism/include}
PRISM_LIB=${PRISM_LIB:-build/libprism.a}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-srcerr.XXXXXX") || exit 2
writer_pid=
spinel_pid=
watchdog_pid=
cleanup() {
  [ -n "$watchdog_pid" ] && kill "$watchdog_pid" 2>/dev/null
  [ -n "$spinel_pid" ] && kill "$spinel_pid" 2>/dev/null
  [ -n "$writer_pid" ] && kill "$writer_pid" 2>/dev/null
  rm -rf "$tmp"
}
trap cleanup EXIT
ok=1
fail() { echo "source-errors-test: FAIL ($1)"; ok=0; }

# 1. C unit tests directly exercising sp_source.c (mmap, file, fallback,
#    checksum, rich errors in PLAIN/STYLE/COLOR, UTF-8 fallback) and
#    NodeTable's nt_put_file_checksum / nt_file_checksum.
cat > "$tmp/unit.c" <<'EOF'
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <prism.h>
#include "node_table.h"
#include "sp_source.c"

void *sp_xmalloc(size_t n) { void *p = malloc(n ? n : 1); assert(p != NULL); return p; }
void *sp_xcalloc(size_t n, size_t sz) { void *p = calloc(n ? n : 1, sz ? sz : 1); assert(p != NULL); return p; }
void *sp_xrealloc(void *p, size_t n) { void *q = realloc(p, n ? n : 1); assert(q != NULL); return q; }
char *sp_xstrdup(const char *s) { size_t n = strlen(s) + 1; char *d = (char *)sp_xmalloc(n); memcpy(d, s, n); return d; }

static void write_bytes(const char *path, const uint8_t *buf, size_t len) {
  FILE *f = fopen(path, "wb");
  assert(f != NULL);
  if (len) assert(fwrite(buf, 1, len, f) == len);
  assert(fclose(f) == 0);
}

static uint64_t parse_checksum(const char *src) {
  pm_parser_t p;
  pm_parser_init(&p, (const uint8_t *)src, strlen(src), NULL);
  pm_node_t *root = pm_parse(&p);
  uint64_t h = sp_parser_checksum(&p);
  pm_node_destroy(&p, root);
  pm_parser_free(&p);
  return h;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const char *dir = argv[1];
  char path[1024];

  /* 1a. Missing file & directory errors */
  sp_source_init_result_t res = SP_SOURCE_INIT_SUCCESS;
  snprintf(path, sizeof path, "%s/does_not_exist.rb", dir);
  assert(sp_source_mapped_new(path, 0, &res) == NULL);
  assert(res == SP_SOURCE_INIT_ERROR_GENERIC);

  assert(sp_source_mapped_new(dir, 0, &res) == NULL);
  assert(res == SP_SOURCE_INIT_ERROR_DIRECTORY);

#if defined(SP_HAS_POSIX_MMAP)
  /* Non-regular file (FIFO) returns SP_SOURCE_INIT_ERROR_NON_REGULAR */
  snprintf(path, sizeof path, "%s/unit_fifo.rb", dir);
  assert(mkfifo(path, 0600) == 0);
  assert(sp_source_mapped_new(path, O_NONBLOCK, &res) == NULL);
  assert(res == SP_SOURCE_INIT_ERROR_NON_REGULAR);
#endif

  /* 1b. Empty 0-byte file */
  snprintf(path, sizeof path, "%s/empty.rb", dir);
  write_bytes(path, (const uint8_t *)"", 0);
  sp_source_t *s0 = sp_source_mapped_new(path, 0, &res);
  assert(s0 != NULL && res == SP_SOURCE_INIT_SUCCESS);
  assert(sp_source_length(s0) == 0);
  assert(s0->type == SP_SOURCE_CONSTANT);
  sp_source_free(s0);

  /* 1c. Exact page-multiple files (4096 and 16384 bytes) */
  size_t sizes[2] = { 4096, 16384 };
  for (int i = 0; i < 2; i++) {
    size_t sz = sizes[i];
    uint8_t *buf = (uint8_t *)malloc(sz);
    assert(buf != NULL);
    memset(buf, '#', sz);
    buf[sz - 7] = '\n';
    memcpy(buf + sz - 6, "x = 1\n", 6);
    snprintf(path, sizeof path, "%s/page_%zu.rb", dir, sz);
    write_bytes(path, buf, sz);

    sp_source_t *sm = sp_source_mapped_new(path, 0, &res);
    assert(sm != NULL && res == SP_SOURCE_INIT_SUCCESS);
    assert(sp_source_length(sm) == sz);
    assert(memcmp(sp_source_source(sm), buf, sz) == 0);
#if defined(SP_HAS_POSIX_MMAP) || defined(_WIN32)
    assert(sm->type == SP_SOURCE_MAPPED);
#endif
    sp_source_free(sm);

    sp_source_t *sf = sp_source_file_new(path, &res);
    assert(sf != NULL && res == SP_SOURCE_INIT_SUCCESS);
    assert(sp_source_length(sf) == sz);
    assert(memcmp(sp_source_source(sf), buf, sz) == 0);
    assert(sf->type == SP_SOURCE_OWNED);
    sp_source_free(sf);
    free(buf);
  }

  /* 1d. sp_parser_checksum() determinism, sensitivity, and __END__ exclusion */
  uint64_t h1 = parse_checksum("def f(x)\n  x + 1\nend\n");
  uint64_t h2 = parse_checksum("def f(x)\n  x + 1\nend\n");
  uint64_t h3 = parse_checksum("def f(x)\n  x + 2\nend\n");
  assert(h1 == h2);
  assert(h1 != h3);
  uint64_t hd1 = parse_checksum("puts DATA.read\n__END__\npayload one\n");
  uint64_t hd2 = parse_checksum("puts DATA.read\n__END__\ncompletely different payload\n");
  assert(hd1 == hd2);

  /* 1e. NodeTable per-file checksum storage */
  NodeTable *nt = nt_new_table();
  assert(nt_file_checksum(nt, 0) == 0);
  nt_put_file_checksum(nt, 0, h1);
  nt_put_file_checksum(nt, 3, h3);
  assert(nt_file_checksum(nt, 0) == h1);
  assert(nt_file_checksum(nt, 1) == 0);
  assert(nt_file_checksum(nt, 3) == h3);
  assert(nt_file_checksum(nt, 99) == 0);
  nt_free(nt);

  /* 1f. sp_errors_format(): PLAIN, STYLE, COLOR, gap divider, non-UTF-8 */
  const char *bad =
    "def first\n"
    "  x = 1 +\n"
    "end\n"
    "line4 = 4\n"
    "line5 = 5\n"
    "line6 = 6\n"
    "line7 = 7\n"
    "line8 = 8\n"
    "def second\n"
    "  y = [1, 2,\n"
    "end\n";
  pm_options_t opts = { 0 };
  pm_options_line_set(&opts, 1);
  pm_options_filepath_set(&opts, "sample.rb");
  pm_parser_t p;
  pm_parser_init(&p, (const uint8_t *)bad, strlen(bad), &opts);
  pm_node_t *root = pm_parse(&p);
  assert(p.error_list.size > 0);

  pm_buffer_t bplain, bstyle, bcolor;
  assert(pm_buffer_init(&bplain));
  assert(pm_buffer_init(&bstyle));
  assert(pm_buffer_init(&bcolor));

  assert(sp_errors_format(&p, &bplain, SP_ERRORS_FORMAT_PLAIN) == PM_ERROR_LEVEL_SYNTAX);
  assert(sp_errors_format(&p, &bstyle, SP_ERRORS_FORMAT_STYLE) == PM_ERROR_LEVEL_SYNTAX);
  assert(sp_errors_format(&p, &bcolor, SP_ERRORS_FORMAT_COLOR) == PM_ERROR_LEVEL_SYNTAX);

  pm_buffer_append_byte(&bplain, '\0');
  pm_buffer_append_byte(&bstyle, '\0');
  pm_buffer_append_byte(&bcolor, '\0');

  assert(strstr(pm_buffer_value(&bplain), "sample.rb:") != NULL);
  assert(strstr(pm_buffer_value(&bplain), "syntax errors found") != NULL);
  assert(strstr(pm_buffer_value(&bplain), ">  3 | end") != NULL);
  assert(strstr(pm_buffer_value(&bplain), "> 11 | end") != NULL);
  assert(strstr(pm_buffer_value(&bplain), "^~~") != NULL);
  assert(strstr(pm_buffer_value(&bplain), "~~~~~~") != NULL);
  assert(strstr(pm_buffer_value(&bplain), "\033[") == NULL);

  assert(strstr(pm_buffer_value(&bstyle), "\033[1m^") != NULL);
  assert(strstr(pm_buffer_value(&bcolor), "\033[1;31m^") != NULL);
  assert(strstr(pm_buffer_value(&bcolor), "\033[2m") != NULL);

  pm_buffer_free(&bplain);
  pm_buffer_free(&bstyle);
  pm_buffer_free(&bcolor);
  pm_node_destroy(&p, root);
  pm_parser_free(&p);
  pm_options_free(&opts);

  /* Non-UTF-8 error falls back to plain file:line: message */
  const uint8_t non_utf8[] = "# encoding: binary\nx = \"\xff\" +\n";
  pm_options_t bopts = { 0 };
  pm_options_line_set(&bopts, 1);
  pm_options_filepath_set(&bopts, "bin.rb");
  pm_parser_t bp;
  pm_parser_init(&bp, non_utf8, sizeof(non_utf8) - 1, &bopts);
  pm_node_t *broot = pm_parse(&bp);
  assert(bp.error_list.size > 0);
  pm_buffer_t bbin;
  assert(pm_buffer_init(&bbin));
  assert(sp_errors_format(&bp, &bbin, SP_ERRORS_FORMAT_COLOR) == PM_ERROR_LEVEL_SYNTAX);
  pm_buffer_append_byte(&bbin, '\0');
  assert(strstr(pm_buffer_value(&bbin), "bin.rb:2: syntax errors found") != NULL);
  assert(strstr(pm_buffer_value(&bbin), "\xff") == NULL);
  pm_buffer_free(&bbin);
  pm_node_destroy(&bp, broot);
  pm_parser_free(&bp);
  pm_options_free(&bopts);

  /* Non-UTF-8 on a neighboring context line also falls back cleanly */
  const uint8_t ctx_non_utf8[] = "# encoding: binary\n# \xff\nx = 1 +\n";
  pm_options_t copts = { 0 };
  pm_options_line_set(&copts, 1);
  pm_options_filepath_set(&copts, "ctx_bin.rb");
  pm_parser_t cp;
  pm_parser_init(&cp, ctx_non_utf8, sizeof(ctx_non_utf8) - 1, &copts);
  pm_node_t *croot = pm_parse(&cp);
  assert(cp.error_list.size > 0);
  pm_buffer_t bctx;
  assert(pm_buffer_init(&bctx));
  assert(sp_errors_format(&cp, &bctx, SP_ERRORS_FORMAT_PLAIN) == PM_ERROR_LEVEL_SYNTAX);
  pm_buffer_append_byte(&bctx, '\0');
  assert(strstr(pm_buffer_value(&bctx), "ctx_bin.rb:3: syntax errors found") != NULL);
  assert(strstr(pm_buffer_value(&bctx), "\xff") == NULL);
  pm_buffer_free(&bctx);
  pm_node_destroy(&cp, croot);
  pm_parser_free(&cp);
  pm_options_free(&copts);

  /* Six-digit line numbers keep gutter and caret aligned */
  const char *six = "a = 1\nb = (1 + )\n";
  pm_options_t sopts = { 0 };
  pm_options_line_set(&sopts, 99999);
  pm_options_filepath_set(&sopts, "big.rb");
  pm_parser_t sp6;
  pm_parser_init(&sp6, (const uint8_t *)six, strlen(six), &sopts);
  pm_node_t *sroot = pm_parse(&sp6);
  assert(sp6.error_list.size > 0);
  pm_buffer_t bsix;
  assert(pm_buffer_init(&bsix));
  assert(sp_errors_format(&sp6, &bsix, SP_ERRORS_FORMAT_PLAIN) == PM_ERROR_LEVEL_SYNTAX);
  pm_buffer_append_byte(&bsix, '\0');
  assert(strstr(pm_buffer_value(&bsix), "   99999 | a = 1\n") != NULL);
  assert(strstr(pm_buffer_value(&bsix), "> 100000 | b = (1 + )\n") != NULL);
  assert(strstr(pm_buffer_value(&bsix), "         |          ^") != NULL);
  pm_buffer_free(&bsix);
  pm_node_destroy(&sp6, sroot);
  pm_parser_free(&sp6);
  pm_options_free(&sopts);

  /* Error right before __END__ must not leak DATA payload lines into context */
  const char *with_data = "x = 1 +\n__END__\nSECRET_DATA_PAYLOAD\n";
  pm_options_t dopts = { 0 };
  pm_options_line_set(&dopts, 1);
  pm_options_filepath_set(&dopts, "data_err.rb");
  pm_parser_t dp;
  pm_parser_init(&dp, (const uint8_t *)with_data, strlen(with_data), &dopts);
  pm_node_t *droot = pm_parse(&dp);
  assert(dp.error_list.size > 0);
  pm_buffer_t bdata;
  assert(pm_buffer_init(&bdata));
  assert(sp_errors_format(&dp, &bdata, SP_ERRORS_FORMAT_PLAIN) == PM_ERROR_LEVEL_SYNTAX);
  pm_buffer_append_byte(&bdata, '\0');
  assert(strstr(pm_buffer_value(&bdata), "SECRET_DATA_PAYLOAD") == NULL);
  pm_buffer_free(&bdata);
  pm_node_destroy(&dp, droot);
  pm_parser_free(&dp);
  pm_options_free(&dopts);

  /* Two distant errors on one long line render separate excerpts */
  const char *long_two =
    "def a(1); x = \"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"; def b(2); end; end\n";
  pm_options_t lopts = { 0 };
  pm_options_line_set(&lopts, 1);
  pm_options_filepath_set(&lopts, "long.rb");
  pm_parser_t lp;
  pm_parser_init(&lp, (const uint8_t *)long_two, strlen(long_two), &lopts);
  pm_node_t *lroot = pm_parse(&lp);
  assert(lp.error_list.size >= 2);
  pm_buffer_t blong;
  assert(pm_buffer_init(&blong));
  assert(sp_errors_format(&lp, &blong, SP_ERRORS_FORMAT_PLAIN) == PM_ERROR_LEVEL_SYNTAX);
  pm_buffer_append_byte(&blong, '\0');
  const char *first_ex = strstr(pm_buffer_value(&blong), "> 1 | ");
  assert(first_ex != NULL);
  assert(strstr(first_ex + 6, "> 1 | ...") != NULL);
  pm_buffer_free(&blong);
  pm_node_destroy(&lp, lroot);
  pm_parser_free(&lp);
  pm_options_free(&lopts);

  /* Embedded control characters (CR, ESC) are escaped and caret width tracks them */
  const char *ctrl = "# comment\rwith\x1b[31mctrl\nx = \"\r\" + )\n";
  pm_options_t ctrl_opts = { 0 };
  pm_options_line_set(&ctrl_opts, 1);
  pm_options_filepath_set(&ctrl_opts, "ctrl.rb");
  pm_parser_t ctrl_p;
  pm_parser_init(&ctrl_p, (const uint8_t *)ctrl, strlen(ctrl), &ctrl_opts);
  pm_node_t *ctrl_root = pm_parse(&ctrl_p);
  assert(ctrl_p.error_list.size > 0);
  pm_buffer_t bctrl;
  assert(pm_buffer_init(&bctrl));
  assert(sp_errors_format(&ctrl_p, &bctrl, SP_ERRORS_FORMAT_PLAIN) == PM_ERROR_LEVEL_SYNTAX);
  pm_buffer_append_byte(&bctrl, '\0');
  assert(strstr(pm_buffer_value(&bctrl), "# comment\\x0dwith\\x1b[31mctrl\n") != NULL);
  assert(strstr(pm_buffer_value(&bctrl), "> 2 | x = \"\\x0d\" + )\n") != NULL);
  assert(strstr(pm_buffer_value(&bctrl), "    |              ^") != NULL);
  assert(strchr(pm_buffer_value(&bctrl), '\r') == NULL);
  assert(strchr(pm_buffer_value(&bctrl), '\x1b') == NULL);
  pm_buffer_free(&bctrl);
  pm_node_destroy(&ctrl_p, ctrl_root);
  pm_parser_free(&ctrl_p);
  pm_options_free(&ctrl_opts);

  /* Bridged non-UTF-8 context line between nearby errors (gap == 5) triggers plain fallback */
  const uint8_t bridge_bin[] = "# encoding: binary\ndef f(1); end\na = 1\nb = 2\n# \xff\nc = 3\ndef g(2); end\n";
  pm_options_t br_opts = { 0 };
  pm_options_line_set(&br_opts, 1);
  pm_options_filepath_set(&br_opts, "bridge.rb");
  pm_parser_t br_p;
  pm_parser_init(&br_p, bridge_bin, sizeof(bridge_bin) - 1, &br_opts);
  pm_node_t *br_root = pm_parse(&br_p);
  assert(br_p.error_list.size >= 2);
  pm_buffer_t bbr;
  assert(pm_buffer_init(&bbr));
  assert(sp_errors_format(&br_p, &bbr, SP_ERRORS_FORMAT_PLAIN) == PM_ERROR_LEVEL_SYNTAX);
  pm_buffer_append_byte(&bbr, '\0');
  assert(strstr(pm_buffer_value(&bbr), "\xff") == NULL);
  assert(strstr(pm_buffer_value(&bbr), "> ") == NULL);
  pm_buffer_free(&bbr);
  pm_node_destroy(&br_p, br_root);
  pm_parser_free(&br_p);
  pm_options_free(&br_opts);

  /* Many errors on one long line validate the line once without quadratic slowdown */
  size_t rep = 500;
  size_t mlen = rep * 8 + 2;
  char *many = (char *)malloc(mlen);
  assert(many != NULL);
  for (size_t i = 0; i < rep; i++) memcpy(many + i * 8, "a = 1\\; ", 8);
  many[rep * 8] = '\n';
  many[rep * 8 + 1] = '\0';
  pm_options_t mopts = { 0 };
  pm_options_line_set(&mopts, 1);
  pm_options_filepath_set(&mopts, "many.rb");
  pm_parser_t mp;
  pm_parser_init(&mp, (const uint8_t *)many, rep * 8 + 1, &mopts);
  pm_node_t *mroot = pm_parse(&mp);
  assert(mp.error_list.size >= rep);
  pm_buffer_t bmany;
  assert(pm_buffer_init(&bmany));
  assert(sp_errors_format(&mp, &bmany, SP_ERRORS_FORMAT_PLAIN) == PM_ERROR_LEVEL_SYNTAX);
  pm_buffer_append_byte(&bmany, '\0');
  assert(strstr(pm_buffer_value(&bmany), "many.rb:1: syntax errors found") != NULL);
  pm_buffer_free(&bmany);
  pm_node_destroy(&mp, mroot);
  pm_parser_free(&mp);
  pm_options_free(&mopts);
  free(many);

  return 0;
}
EOF

if $CC $CFLAGS -UNDEBUG -O2 -Wall -Wextra -Wno-unused-function -Isrc -I"$PRISM_INC" \
     "$tmp/unit.c" build/csrc/node_table.o "$PRISM_LIB" $LDFLAGS -o "$tmp/unit" >"$tmp/cc.out" 2>&1; then
  "$tmp/unit" "$tmp" || fail "C unit tests failed"
else
  fail "C unit test compile failed"
  cat "$tmp/cc.out"
fi

# 2. End-to-end CLI checks: rich snippet + directory check + page-boundary mmap
#    + non-regular file (FIFO).
if "$SPINEL" -c "$tmp" -o "$tmp/dir.c" >/dev/null 2>"$tmp/dir.err"; then
  fail "directory source unexpectedly compiled"
fi
grep -q "Is a directory" "$tmp/dir.err" || { fail "directory source did not report Is a directory"; cat "$tmp/dir.err"; }
if "$SPINEL" -c "$tmp/no_such_file.rb" -o "$tmp/miss.c" >/dev/null 2>"$tmp/miss.err"; then
  fail "missing source unexpectedly compiled"
fi
grep -q "No such file" "$tmp/miss.err" || { fail "missing source did not report No such file"; cat "$tmp/miss.err"; }

cat > "$tmp/bad.rb" <<'EOF'
def greet(name)
  x = [1, 2,
end
EOF
if "$SPINEL" -c "$tmp/bad.rb" -o "$tmp/bad.c" 2>"$tmp/bad.err"; then
  fail "syntax-invalid file unexpectedly compiled"
fi
grep -q '^Parse errors in ' "$tmp/bad.err" || fail "missing Parse errors header"
grep -q "bad.rb:2: syntax error" "$tmp/bad.err" || fail "missing file:line syntax error header"
if grep -q "bad.rb:3:1: unexpected" "$tmp/bad.err"; then
  fail "duplicate legacy file:line:col line still printed alongside rich format"
fi
grep -q '> 3 | end' "$tmp/bad.err" || fail "missing rich snippet line"
grep -q '\^~~' "$tmp/bad.err" || fail "missing caret underline"
if grep -q "$(printf '\033')" "$tmp/bad.err"; then
  fail "ANSI color emitted when stderr is not a TTY"
fi

# #<SPINEL_SOURCE> inside a string literal OR after __END__ (even past a NUL
# byte) must NOT trigger source-marker remapping.
python3 - "$tmp/str_marker.rb" <<'EOF'
import sys
data = b's = "#<SPINEL_SOURCE>fake.erb:99"\nputs s\n__END__\nab\x00cd\n#<SPINEL_SOURCE>data_fake.erb:1\n'
open(sys.argv[1], "wb").write(data)
EOF
"$SPINEL" -S "$tmp/str_marker.rb" > "$tmp/str_marker.c" 2>"$tmp/sm.err" || {
  fail "string-literal/DATA marker file failed to compile"
  cat "$tmp/sm.err"
}
if grep -q '^#line .*"fake\.erb"\|^#line .*"data_fake\.erb"' "$tmp/str_marker.c"; then
  fail "#<SPINEL_SOURCE> inside a string literal or DATA triggered #line remapping"
fi

# Exact 16384-byte file (Apple Silicon page boundary) with #<SPINEL_SOURCE>
# marker and __END__ containing an embedded NUL byte.
python3 - "$tmp/page16k.rb" <<'EOF'
import sys
head = b"#<SPINEL_SOURCE>virt.rb:10\nputs DATA.read.bytesize\n__END__\n"
tail = b"ab\x00cd"
pad = b"#" * (16384 - len(head) - len(tail) - 1) + b"\n"
data = pad + head + tail
assert len(data) == 16384
open(sys.argv[1], "wb").write(data)
EOF
"$SPINEL" -c "$tmp/page16k.rb" -o "$tmp/page16k.c" >/dev/null 2>"$tmp/p16.err" || {
  fail "16384-byte mmap file failed to compile"
  cat "$tmp/p16.err"
}

# Non-regular file (single-open named FIFO): file_exists uses stat/access and
# sp_source_open_file streams from the single open fd without reopening.
if mkfifo "$tmp/in.rb"; then
  (printf 'puts 123\n' > "$tmp/in.rb") &
  writer_pid=$!
  "$SPINEL" -c "$tmp/in.rb" -o "$tmp/fifo.c" >/dev/null 2>"$tmp/fifo.err" &
  spinel_pid=$!
  (
    trap 'kill "$sp" 2>/dev/null; exit 0' TERM INT
    sleep 15 &
    sp=$!
    wait "$sp"
    kill "$spinel_pid" 2>/dev/null
  ) &
  watchdog_pid=$!
  fifo_ok=1
  if ! wait "$spinel_pid"; then
    fifo_ok=0
    fail "FIFO non-regular source fallback failed"
    cat "$tmp/fifo.err"
  fi
  spinel_pid=
  kill "$watchdog_pid" 2>/dev/null
  wait "$watchdog_pid" 2>/dev/null
  watchdog_pid=
  if [ "$fifo_ok" -eq 0 ]; then
    kill "$writer_pid" 2>/dev/null
    wait "$writer_pid" 2>/dev/null
  else
    (
      trap 'kill "$sp" 2>/dev/null; exit 0' TERM INT
      sleep 5 &
      sp=$!
      wait "$sp"
      kill "$writer_pid" 2>/dev/null
    ) &
    watchdog_pid=$!
    if ! wait "$writer_pid" 2>/dev/null; then
      fail "FIFO writer did not complete cleanly"
    fi
    kill "$watchdog_pid" 2>/dev/null
    wait "$watchdog_pid" 2>/dev/null
    watchdog_pid=
  fi
  writer_pid=
else
  fail "mkfifo failed for FIFO non-regular source test"
fi

[ $ok -eq 1 ] && echo "source-errors-test: pass" || exit 1
