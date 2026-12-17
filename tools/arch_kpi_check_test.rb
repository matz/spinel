#!/usr/bin/env ruby
# frozen_string_literal: true
# Self-test for tools/arch_kpi_check.rb.
require "fileutils"
require "open3"
require "rbconfig"
require "tmpdir"

SCRIPT = File.expand_path("arch_kpi_check.rb", __dir__)
$failed = false

def ok(cond, msg)
  if cond
    puts "ok   #{msg}"
  else
    warn "FAIL #{msg}"
    $failed = true
  end
end

def run_kpi(*args)
  Open3.capture3(RbConfig.ruby, SCRIPT, *args)
end

Dir.mktmpdir("spinel-arch-kpi-") do |dir|
  FileUtils.mkdir_p(File.join(dir, "src"))
  FileUtils.mkdir_p(File.join(dir, "tools"))
  File.binwrite(File.join(dir, "src/codegen_sample.c"), <<~C)
    /* comp_ntype(c, x) in a comment must not count */
    // infer_type(c, x) in a line comment must not count
    static void f(Compiler *c, int x) {
      TyKind t = comp_ntype(c, x);
      const char *s = "comp_ntype(c, x) in a string must not count";
      buf_puts(b, "SP_GC_ROOT(_t1);");
      /* SP_GC_ROOT(_t2); in a comment must not count */
      buf_puts(b, "SP_STR_TO(lv_x, v)");
    }
  C
  File.binwrite(File.join(dir, "src/codegen_internal.h"), <<~H)
    #define g_foo (g_cg.foo)
    extern int g_bar;
  H

  out, err, st = run_kpi("--root", dir, "--update")
  ok(st.success? && out.include?("updated"), "--update writes baseline (#{err})")

  base = File.binread(File.join(dir, "tools/arch_kpi.baseline"))
  ok(base.include?("cg_comp_ntype             1"), "counts comp_ntype outside comments/strings")
  ok(base.include?("cg_infer_calls            0"), "ignores infer_type in comments")
  ok(base.include?("cg_gc_root                1"), "counts SP_GC_ROOT inside string literals, ignores comments")
  ok(base.include?("cg_sp_str_to              1"), "counts SP_STR_TO inside string literals")
  ok(base.include?("cg_globals                2"), "counts g_* macros and externs in codegen_internal.h")

  out, err, st = run_kpi("--root", dir)
  ok(st.success? && out.include?("pass"), "passes when all KPIs match baseline (#{err})")

  # Regress cg_comp_ntype by adding one more call
  File.binwrite(File.join(dir, "src/codegen_sample.c"),
                File.binread(File.join(dir, "src/codegen_sample.c")) +
                "\nstatic void g(Compiler *c, int y) { (void)comp_ntype(c, y); }\n")
  _, err, st = run_kpi("--root", dir)
  ok(!st.success? && err.include?("cg_comp_ntype: 2 > ceiling 1"), "fails when a KPI exceeds its ceiling")

  # Either mutation reintroduces an analysis write in codegen.
  %w[comp_set_ntype lv_set_storage_type].each do |helper|
    File.binwrite(File.join(dir, "src/codegen_sample.c"), "void f(void) { #{helper}(); }\n")
    _, err, st = run_kpi("--root", dir)
    ok(!st.success? && err.include?("cg_type_mut: 1 > ceiling 0"), "rejects #{helper}")
  end

  # Each retired String helper must independently trip the zero ceiling.
  %w[emit_ctype_h emit_unbox_text_h emit_coerce_text_h].each do |helper|
    File.binwrite(File.join(dir, "src/codegen_sample.c"), "void f(void) { #{helper}(); }\n")
    _, err, st = run_kpi("--root", dir)
    ok(!st.success? && err.include?("cg_dual_face_h: 1 > ceiling 0"), "rejects #{helper}")
  end

  # Improve cg_comp_ntype below baseline
  File.binwrite(File.join(dir, "src/codegen_sample.c"), <<~C)
    static void f(Compiler *c, int x) {
      (void)c; (void)x;
    }
  C
  out, err, st = run_kpi("--root", dir)
  ok(st.success? && err.include?("improved cg_comp_ntype: 0 < ceiling 1"), "passes and notes improvement below ceiling")

  # Verify git --staged and --rev modes
  system("git", "-C", dir, "init", "-q") or raise "git init failed"
  system("git", "-C", dir, "config", "user.email", "test@example.com")
  system("git", "-C", dir, "config", "user.name", "Test")
  system("git", "-C", dir, "add", ".")
  _, err, st = run_kpi("--root", dir, "--staged")
  ok(st.success?, "--staged mode passes (#{err})")
  system("git", "-C", dir, "commit", "-q", "-m", "init")
  _, err, st = run_kpi("--root", dir, "--rev", "HEAD")
  ok(st.success?, "--rev HEAD mode passes (#{err})")
  # Verify C backslash-newline line splicing and function-size edge cases
  File.binwrite(File.join(dir, "src/codegen_splice.c"),
                "// continued comment \\\n" \
                "comp_ntype(c, ignored_comment);\n" \
                "static void sp_fn(Compiler *c, int x) {\n" \
                "  const char *s = \"continued string \\\n" \
                "comp_ntype(c, ignored_string)\";\n" \
                "  TyKind t = comp_ntype\\\n" \
                "(c, x);\n" \
                "  (void)s; (void)t;\n" \
                "}\n" \
                "static int\n" \
                "exact_limit(\n" \
                "  int a,\n" \
                "  int b\n" \
                ")\n" \
                "{\n" + ("  a += b;\n" * 998) + "}\n" \
                "static int\n" \
                "split_big(int a)\n" \
                "{\n" + ("  a++;\n" * 1000) + "}\n")
  out, err, st = run_kpi("--root", dir, "--update")
  ok(st.success?, "--update handles spliced tokens and split signatures (#{err})")
  base2 = File.binread(File.join(dir, "tools/arch_kpi.baseline"))
  ok(base2.include?("cg_comp_ntype             1"), "detects spliced call and ignores spliced comment/string")
  ok(base2.include?("src_big_funcs             1"), "counts split-signature big function and excludes exact 1000-line body")
end

exit($failed ? 1 : 0)
