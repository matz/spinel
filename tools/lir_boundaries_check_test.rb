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

def write_fixture(dir, codegen_c:, call_plan_c:, lir_lower_c:, cg_text_passes: 0)
  FileUtils.mkdir_p(File.join(dir, "src"))
  FileUtils.mkdir_p(File.join(dir, "tools"))
  %w[lir.h lir_internal.h lir.c lir_plan.c lir_emit.c].each do |f|
    File.binwrite(File.join(dir, "src", f), "#include <stdint.h>\n")
  end
  File.binwrite(File.join(dir, "src/call_plan.h"), "int review_lir_only(int x);\n")
  File.binwrite(File.join(dir, "src/call_plan.c"), call_plan_c)
  File.binwrite(File.join(dir, "src/codegen.c"), codegen_c)
  File.binwrite(File.join(dir, "src/lir_lower.c"), lir_lower_c)
  File.binwrite(File.join(dir, "tools/arch_kpi.baseline"), "cg_text_passes #{cg_text_passes}\n")
end

Dir.mktmpdir("spinel-lir-boundaries-") do |dir|
  # Baseline passing fixture: review_lir_only has a legacy caller, 0 text passes.
  write_fixture(
    dir,
    codegen_c: "static void emit_plain(Buf *b) { buf_puts(b, \"ok\"); }\nstatic int use_legacy(int x) { return review_lir_only(x); }\n",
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

  # Negative fixture 1: split-signature, attributed, and multi-item-line
  # declarations/definitions with no legacy caller must all fail.
  write_fixture(
    dir,
    codegen_c: <<~C,
      static void emit_plain(Buf *b) { buf_puts(b, "ok"); }
      struct S { int a; }; int review_lir_only(int x);
      int review_lir_only(int x); int other_decl(int y);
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
     "rejects split-signature, attributed, self-recursive, and multi-item-line definitions when called only from lir_lower.c (#{err})")

  # Negative fixture 2: nonmatching-name Buf* rewrite pass in codegen.c must fail.
  write_fixture(
    dir,
    codegen_c: <<~C,
      static int use_legacy(int x) { return review_lir_only(x); }
      static void new_text_cleanup(Buf *body) {
        buf_erase(body, 0, 1);
      }
    C
    call_plan_c: "int\nreview_lir_only(int x)\n{\n  return x;\n}\n",
    lir_lower_c: "static int lower(int x) { return review_lir_only(x); }\n",
    cg_text_passes: 0
  )
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("text-pass-ceiling: 1 C-text rewrite passes in src/codegen.c > ceiling 0 (new_text_cleanup)"),
     "rejects nonmatching-name Buf* rewrite pass in codegen.c (#{err})")

  # Negative fixture 3: missing src/codegen.c or src/lir_lower.c fails cleanly.
  FileUtils.rm_f(File.join(dir, "src/codegen.c"))
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("text-pass-ceiling: missing src/codegen.c"),
     "fails cleanly when src/codegen.c is missing (#{err})")

  FileUtils.rm_f(File.join(dir, "src/lir_lower.c"))
  _, err, st = run_check("--root", dir)
  ok(!st.success? && err.include?("no-name-match: missing src/lir_lower.c"),
     "fails cleanly when src/lir_lower.c is missing (#{err})")
end

exit($failed ? 1 : 0)
