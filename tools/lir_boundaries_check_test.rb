#!/usr/bin/env ruby
# frozen_string_literal: true
# Self-test for tools/lir_boundaries_check.rb.
require "fileutils"
require "open3"
require "rbconfig"
require "tmpdir"

SCRIPT = File.expand_path("lir_boundaries_check.rb", __dir__)
$failed = false

def ok(cond, msg)
  if cond
    puts "ok   #{msg}"
  else
    warn "FAIL #{msg}"
    $failed = true
  end
end

def run_check(*args)
  Open3.capture3(RbConfig.ruby, SCRIPT, *args)
end

LAYER1_STUB_HEADERS = %w[
  src/call_plan.h
  src/builtin_ops.h
  src/builtin_names.h
  src/poll_plan.h
  src/repr.h
  src/holder.h
  src/value_pos.h
  src/analyze.h
  src/codegen_call_arms.h
  src/codegen_internal.h
].freeze

def write_fixture(dir, codegen_c:, call_plan_c:, lir_lower_c:, call_plan_h: "int review_lir_only(int x);\n", cg_text_passes: 0)
  FileUtils.mkdir_p(File.join(dir, "src"))
  FileUtils.mkdir_p(File.join(dir, "tools"))
  %w[lir.h lir_internal.h lir.c lir_plan.c lir_emit.c].each do |f|
    File.binwrite(File.join(dir, "src", f), "#include <stdint.h>\n")
  end
  LAYER1_STUB_HEADERS.each do |hdr|
    File.binwrite(File.join(dir, hdr), hdr == "src/call_plan.h" ? call_plan_h : "/* stub */\n")
  end
  File.binwrite(File.join(dir, "src/call_plan.c"), call_plan_c)
  File.binwrite(File.join(dir, "src/codegen.c"), codegen_c)
  File.binwrite(File.join(dir, "src/codegen_lir_lower.c"), lir_lower_c)
  File.binwrite(File.join(dir, "tools/arch_kpi.baseline"), "cg_text_passes #{cg_text_passes}\n")
end

Dir.mktmpdir("spinel-lir-boundaries-") do |dir|
  # Baseline passing fixture: review_lir_only has a legacy caller, 0 text passes.
  write_fixture(
    dir,
    codegen_c: "static void emit_plain(Buf *b) { Buf *c = b; const char *p = c->p; if (p) buf_puts(c, \"ok\"); }\nstatic int use_legacy(int x) { return review_lir_only(x); }\n",
    call_plan_c: "int\nreview_lir_only(int x)\n{\n  return x;\n}\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  out, err, st = run_check("--root", dir)
  ok(st.success? && out.include?("pass"), "passes when Layer 1 query has a legacy caller and no text passes (#{err})")

  # Positive fixture: a #define macro immediately preceding fn's own definition
  # is preserved when stripping fn's definition body.
  write_fixture(
    dir,
    codegen_c: "static void emit_plain(Buf *b) { buf_puts(b, \"ok\"); }\n",
    call_plan_c: "#define CALL_HELPER(x) review_lir_only(x)\n\nint review_lir_only(int x) {\n  return x;\n}\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  out, err, st = run_check("--root", dir)
  ok(st.success? && out.include?("pass"), "preserves #define caller preceding fn's own definition (#{err})")

  # Positive fixture: header-defined inline wrapper called by legacy code counts
  # as a legacy caller of review_lir_only.
  write_fixture(
    dir,
    call_plan_h: "int review_lir_only(int x);\nstatic inline int legacy_wrapper(int x) { return review_lir_only(x); }\n",
    codegen_c: "static int use_legacy(int x) { return legacy_wrapper(x); }\n",
    call_plan_c: "int review_lir_only(int x) { return x; }\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  out, err, st = run_check("--root", dir)
  ok(st.success? && out.include?("pass"), "accepts header-defined inline wrapper when legacy code calls the wrapper (#{err})")

  # Negative fixture: unused or LIR-only header inline wrapper must NOT mask a
  # missing legacy caller.
  write_fixture(
    dir,
    call_plan_h: "int review_lir_only(int x);\nstatic inline int unused_wrapper(int x) { return review_lir_only(x); }\n",
    codegen_c: "static void emit_plain(Buf *b) { buf_puts(b, \"ok\"); }\n",
    call_plan_c: "int review_lir_only(int x) { return x; }\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x) + unused_wrapper(x); }\n",
    cg_text_passes: 0
  )
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("no-lir-only-decision: `review_lir_only`"),
     "rejects header-defined inline wrapper when no legacy C code calls the wrapper (#{err})")

  # Negative fixture: mutual q -> w -> q cycle where only q's own definition
  # calls header inline wrapper w must NOT count as a legacy caller of q.
  write_fixture(
    dir,
    call_plan_h: "int review_lir_only(int x);\nstatic inline int cycle_wrapper(int x) { return review_lir_only(x); }\n",
    codegen_c: "static void emit_plain(Buf *b) { buf_puts(b, \"ok\"); }\n",
    call_plan_c: "int review_lir_only(int x) { return x > 0 ? cycle_wrapper(x - 1) : 0; }\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("no-lir-only-decision: `review_lir_only`"),
     "rejects mutual q -> w -> q cycle when only q calls header inline wrapper w (#{err})")

  # Negative fixture: non-literal include directives in core files fail closed.
  write_fixture(
    dir,
    codegen_c: "static int use_legacy(int x) { return review_lir_only(x); }\n",
    call_plan_c: "int review_lir_only(int x) { return x; }\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  ["#define H \"codegen_internal.h\"\n#include H\n",
   "%:include \"codegen_internal.h\"\n",
   "#include_next \"codegen_internal.h\"\n"].each do |snippet|
    File.binwrite(File.join(dir, "src/lir.c"), snippet)
    _, err, st = run_check("--root", dir)
    ok(!st.success? && err.include?("air-gap: src/lir.c:"),
       "rejects non-literal include directive in core file (#{snippet.lines.last.strip})")
  end

  # Negative fixture 1: split-signature, attributed, grouped-decl, and
  # multi-item-line declarations/definitions with no legacy caller must all fail.
  write_fixture(
    dir,
    call_plan_h: "int other_api(void), review_lir_only(int x);\n",
    codegen_c: <<~C,
      static void emit_plain(Buf *b) { buf_puts(b, "ok"); }
      struct S { int a; }; int review_lir_only(int x);
      int other_decl(int y), review_lir_only(int x);
    C
    call_plan_c: <<~C,
      extern int y; __attribute__((noinline)) int
      review_lir_only(int x)
      {
        return x > 0 ? review_lir_only(x - 1) : 0;
      }
    C
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("no-lir-only-decision: `review_lir_only`"),
     "rejects grouped-decl, split-signature, attributed, self-recursive, and multi-item-line definitions when called only from codegen_lir_lower.c (#{err})")

  # Negative fixture 2: nonmatching-name and local-alias Buf* rewrite passes must fail.
  write_fixture(
    dir,
    codegen_c: <<~C,
      static int use_legacy(int x) { return review_lir_only(x); }
      static void new_text_cleanup(Buf *body) { buf_erase(body, 0, 1); }
      static void alias_buf(Buf *b) { Buf *c = b; c->len = 0; }
      static void alias_ptr(Buf *b) { char *p = b->p; p[0] = 120; }
    C
    call_plan_c: "int\nreview_lir_only(int x)\n{\n  return x;\n}\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("text-pass-ceiling: 3 C-text rewrite passes in src/codegen.c > ceiling 0 (alias_buf, alias_ptr, new_text_cleanup)"),
     "rejects nonmatching-name and local-alias Buf* rewrite passes in codegen.c (#{err})")

  # Negative fixture 3: unbalanced conditional brace layout fails explicitly.
  write_fixture(
    dir,
    codegen_c: <<~C,
      static int use_legacy(int x) { return review_lir_only(x); }
      #if FEATURE
      static void review_take_back(Buf *body) {
      #else
      static void review_take_back(Buf *body) {
      #endif
        body->len = 0;
      }
    C
    call_plan_c: "int\nreview_lir_only(int x)\n{\n  return x;\n}\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("parse-error: src/codegen.c:"),
     "rejects unbalanced conditional brace layout in src/codegen.c (#{err})")

  # Negative fixture 4: missing Layer 1 header, src/codegen.c, or src/codegen_lir_lower.c fails cleanly.
  write_fixture(
    dir,
    codegen_c: "static int use_legacy(int x) { return review_lir_only(x); }\n",
    call_plan_c: "int review_lir_only(int x) { return x; }\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  FileUtils.rm_f(File.join(dir, "src/repr.h"))
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("layer1-header: missing src/repr.h"),
     "fails cleanly when a Layer 1 header is missing (#{err})")

  FileUtils.rm_f(File.join(dir, "src/codegen.c"))
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("text-pass-ceiling: missing src/codegen.c"),
     "fails cleanly when src/codegen.c is missing (#{err})")

  FileUtils.rm_f(File.join(dir, "src/codegen_lir_lower.c"))
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("no-name-match: missing src/codegen_lir_lower.c"),
     "fails cleanly when src/codegen_lir_lower.c is missing (#{err})")
end

exit($failed ? 1 : 0)
