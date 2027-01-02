#!/usr/bin/env ruby
# frozen_string_literal: true
# Self-test for tools/arch_kpi_check.rb.
require "fileutils"
require "open3"
require "rbconfig"
require "tmpdir"
require_relative "arch_kpi_check"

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
  %w[cg_repr_as_ty cg_view_push cg_view_bind].each do |rk|
    ok(!base.match?(/^#{rk}\b/), "--update omits report-only indicator #{rk} from baseline")
  end

  out, err, st = run_kpi("--root", dir)
  ok(st.success? && out.match?(/pass \(\d+ KPIs within ceiling, 3 report-only\)/), "passes when all gated KPIs match baseline (#{err})")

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

  # These families were invisible to the direct type and setter counts.
  # A projection still reads the type when the caller also asks for kind.
  File.binwrite(File.join(dir, "src/codegen_sample.c"), <<~'C')
    void f(void) {
      TyKind t = comp_ntype_settled(c, x);
      if (r.kind && r.as_ty == t) t = p->as_ty;
      t = repr_as_ty /* stored */ (c, x);
      t = repr_of(c, x).as_ty;
      r.as_ty = t;
      (r.as_ty) = t;
      *slot_for(r.as_ty) = t;
      *(table + r.as_ty) = t;
      *slot_for((r.as_ty)) = t;
      ((p->as_ty /* slot */ )) = t;
      if ((r.as_ty) == t) (p->as_ty) += 1;
      Repr init = { .as_ty = t };
      nt_node_set_ref(nt, x, "block", -1);
      nt_set_safe_nav(nt, x, 0);
      nt_node_swap_str(nt, x, "name", s);
      nt_node_restore_str(nt, x, "name", old);
      nt_str_freeze(nt, x);
      nt_range_set_excl(nt, x, 1);
      nt_copy_loc(nt, x, y);
      nt_mark_builtin_call(nt, x);
      nt_clear_builtin_call(nt, x);
      nt_pass_flag_set(nt, x, flag);
      nt_pass_flag_clear(nt, x, flag);
      nt_pass_flags_copy(nt, x, y);
      nt_put_kind(nt, x, kind);
      nt_scope_locals_set(nt, x, names, n);
      nt_decl_in(nt, x, scope);
      nt_local_facts_from(nt, x, y);
      nt_rekey_scope(nt, x, from, to);
      nt_paren_peel(nt, x);
      nt_origin_set(nt, x, y, 'r', 0);
      nt_const_id_set(nt, x, cid);
      nt_const_id_clear(nt);
      nt_add_load_cands(nt, x, files, n);
      nt_note_dropped_target(nt, x);
      nt_const_id(nt, x);
      nt_scope_locals(nt, x, &n);
      nt_pass_flag(nt, x, flag);
      nt_put_file(nt, fid, path);
      nt_put_file_tier(nt, fid, tier);
      nt_put_file_defers(nt, fid);
      nt_put_source_file(nt, path);
      nt_new_table();
      nt_set_pass(nt, "name");
      ast_call(nt, x, "f", -1);
      ast_lvar_read(nt, "v");
      ast_builtin_lambda(nt, x);
      nt_new_node(nt, "CallNode");
      nt_clone_subtree(nt, x);
      nt_import_subtree(nt, src, x);
      // nt_node_set_int(nt, x, "key", 0); comp_ntype_settled(c, x);
      const char *ignored = "nt_new_node( nt_set_ref( repr_as_ty( r.as_ty";
      other_nt_new_node(); other_repr_as_ty(); nt_clone_source(nt, x);
    }
  C
  out, err, st = run_kpi("--root", dir, "--report")
  ok(!st.success?, "type reads and node edits exceed zero ceilings")
  {cg_settled: 1, cg_node_mut: 23, cg_node_create: 6}.each do |key, count|
    ok(err.include?("#{key}: #{count} > ceiling 0") && out.match?(/^#{key}\s+#{count}\s+0\s+\+#{count}\s+codegen_sample.c:#{count}$/),
       "reports #{key} separately with its file count")
  end
  ok(!err.include?("cg_repr_as_ty") && out.match?(/^cg_repr_as_ty\s+9\s+report\s+-\s+codegen_sample.c:9$/),
     "reports cg_repr_as_ty as report-only without failing")

  # Report-only indicators (cg_repr_as_ty, cg_view_push, cg_view_bind) never
  # fail default check or --report, even when their counts grow or when a
  # legacy baseline file still carries numeric entries for them.
  File.binwrite(File.join(dir, "src/codegen_sample.c"), <<~'C')
    void f(void) {
      TyKind t = repr_as_ty(c, x);
      view_push(c, x, t);
      view_push_val(c, y, t);
      view_bind(c, x, "v");
    }
  C
  out, err, st = run_kpi("--root", dir)
  ok(st.success? && !err.include?("FAIL") && !err.match?(/cg_(?:repr_as_ty|view_push|view_bind)/),
     "report-only indicators do not fail default check (#{err})")
  out, err, st = run_kpi("--root", dir, "--report")
  ok(st.success? && err.empty?, "report-only indicators do not fail --report (#{err})")
  {cg_repr_as_ty: 1, cg_view_push: 2, cg_view_bind: 1}.each do |key, count|
    ok(out.match?(/^#{key}\s+#{count}\s+report\s+-\s+codegen_sample.c:#{count}$/),
       "--report shows #{key} count #{count} as report-only")
  end
  saved_base = File.binread(File.join(dir, "tools/arch_kpi.baseline"))
  File.binwrite(File.join(dir, "tools/arch_kpi.baseline"),
                saved_base + "cg_repr_as_ty 0\ncg_view_push 0\ncg_view_bind 99\n")
  _, err, st = run_kpi("--root", dir)
  ok(st.success? && !err.include?("FAIL") && !err.match?(/cg_(?:repr_as_ty|view_push|view_bind)/),
     "legacy baseline entries for report-only KPIs neither fail nor warn (#{err})")
  out, err, st = run_kpi("--root", dir, "--report")
  ok(st.success? && err.empty? &&
     out.match?(/^cg_repr_as_ty\s+1\s+report\s+-\s+codegen_sample.c:1$/) &&
     out.match?(/^cg_view_push\s+2\s+report\s+-\s+codegen_sample.c:2$/) &&
     out.match?(/^cg_view_bind\s+1\s+report\s+-\s+codegen_sample.c:1$/),
     "--report ignores legacy baseline entries for report-only KPIs (#{err})")
  File.binwrite(File.join(dir, "tools/arch_kpi.baseline"), saved_base + "cg_settled report\n")
  _, err, st = run_kpi("--root", dir)
  ok(!st.success? && err.include?("invalid baseline line"), "non-integer baseline value aborts cleanly (#{err})")
  File.binwrite(File.join(dir, "tools/arch_kpi.baseline"), saved_base + "cg_settled -1\n")
  _, err, st = run_kpi("--root", dir)
  ok(!st.success? && err.include?("invalid baseline line"), "negative baseline value aborts cleanly (#{err})")
  File.binwrite(File.join(dir, "tools/arch_kpi.baseline"), saved_base.sub(/^cg_settled\b.*\n/, ""))
  out, err, st = run_kpi("--root", dir, "--report")
  ok(!st.success? && err.include?("cg_settled: missing") && out.match?(/^cg_settled\s+0\s+missing\s+-/),
     "--report labels missing gated baseline as missing (#{err})")
  File.binwrite(File.join(dir, "tools/arch_kpi.baseline"), saved_base)
  _, err, st = run_kpi("--root", dir, "--update", "--report")
  ok(!st.success? && err.include?("cannot be combined with --report"), "--update --report aborts cleanly (#{err})")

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
  system("git", "-C", dir, "config", "user.email", "test@example.com") or raise "git config email failed"
  system("git", "-C", dir, "config", "user.name", "Test") or raise "git config name failed"
  system("git", "-C", dir, "config", "commit.gpgsign", "false") or raise "git config gpgsign failed"
  system("git", "-C", dir, "add", ".") or raise "git add failed"
  _, err, st = run_kpi("--root", dir, "--staged")
  ok(st.success?, "--staged mode passes (#{err})")
  system("git", "-C", dir, "-c", "commit.gpgsign=false", "commit", "-q", "--no-gpg-sign", "-m", "init") or raise "git commit failed"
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
  File.binwrite(File.join(dir, "src/other.h"), "#define g_ignored 1\n")
  File.binwrite(File.join(dir, "src/other.c"),
                "static int\nother_big(int a)\n{\n" + ("  a++;\n" * 1000) + "}\n")
  out, err, st = run_kpi("--root", dir, "--update")
  ok(st.success?, "--update handles spliced tokens, split signatures, and non-codegen files (#{err})")
  base2 = File.binread(File.join(dir, "tools/arch_kpi.baseline"))
  ok(base2.include?("cg_comp_ntype             1"), "detects spliced call and ignores spliced comment/string")
  ok(base2.include?("cg_globals                2"), "ignores unused headers like src/other.h")
  ok(base2.include?("src_big_funcs             2"), "counts split-signature big functions across codegen and non-codegen .c files")
  system("git", "-C", dir, "add", ".") or raise "git add failed"
  _, err, st = run_kpi("--root", dir, "--staged")
  ok(st.success? && err.empty?, "--staged mode matches exact baseline with unused headers and non-codegen .c files (#{err})")
  out, err, st = run_kpi("--root", dir, "--staged", "--report")
  ok(st.success? && err.empty? &&
     out.match?(/^cg_comp_ntype\s+1\s+1\s+0\s+codegen_splice\.c:1$/) &&
     out.match?(/^cg_globals\s+2\s+2\s+0\s+codegen_internal\.h:2$/) &&
     out.match?(/^src_big_funcs\s+2\s+2\s+0\s+/),
     "--staged --report reports exact counts across codegen and non-codegen files (#{err})")
  system("git", "-C", dir, "-c", "commit.gpgsign=false", "commit", "-q", "--no-gpg-sign", "-m", "other files") or raise "git commit failed"
  _, err, st = run_kpi("--root", dir, "--rev", "HEAD")
  ok(st.success? && err.empty?, "--rev HEAD mode matches exact baseline with unused headers and non-codegen .c files (#{err})")
  out, err, st = run_kpi("--root", dir, "--rev", "HEAD", "--report")
  ok(st.success? && err.empty? &&
     out.match?(/^cg_comp_ntype\s+1\s+1\s+0\s+codegen_splice\.c:1$/) &&
     out.match?(/^cg_globals\s+2\s+2\s+0\s+codegen_internal\.h:2$/) &&
     out.match?(/^src_big_funcs\s+2\s+2\s+0\s+/),
     "--rev HEAD --report reports exact counts across codegen and non-codegen files (#{err})")

  # Behavioral cg_text_passes detection: plain emitters do not count, while
  # nonmatching-name Buf* rewriters and split-signature buffer swaps do.
  File.binwrite(File.join(dir, "src/codegen.c"), <<~C)
    static void emit_plain(Buf *b) {
      buf_puts(b, "hello");
    }
  C
  _, err, st = run_kpi("--root", dir)
  ok(st.success? && !err.include?("cg_text_passes"), "plain Buf* emitter does not trip cg_text_passes (#{err})")

  cg_src = <<~C
    static void new_text_cleanup(Buf *body) {
      buf_erase(body, 0, 1);
    }
    static int
    rebuild_output(
      Buf *body
    )
    {
      Buf out = {0};
      *body = out;
      return 1;
    }
    __attribute__((noinline)) static void attr_trim(Buf *body) { body->len -= 1; }
    struct Res struct_shift(Buf *body) { memmove((char *)body->p, body->p + 1, body->len); return (struct Res){0}; }
    static int helper_decl; static void after_semi(Buf *body)
    { --body->len; } static void after_brace(Buf *body) { memset(body->p, ' ', 1); }
    static void alias_buf(Buf *b) { Buf *c = b; c->len = 0; }
    static void alias_buf_comma(Buf *b) { Buf *c, *d; c = b; d = c; d->len = 0; }
    static void alias_ptr(Buf *b) { char *p = b->p; p[0] = 120; }
    static void alias_ptr_comma(Buf *b) { char *p, *q; p = b->p; q = p; q[0] = 0; }
    static void alias_ptr_after_cast(Buf *b) { char *p = b->p; (void)(char *)p, *p = 0; }
    static void alias_buf_write_before_reassign(Buf *b) { Buf tmp = {0}; Buf *out = b; out->len = 0; out = &tmp; }
    static void alias_buf_cond_reassign(Buf *b, int c) { Buf tmp = {0}; Buf *out = b; if (c) { out = &tmp; } out->len = 0; }
    static void alias_buf_chained(Buf *b) { Buf *c = NULL, *d = NULL; c = d = b; d->len = 0; }
    static void alias_ptr_chained(Buf *b) { char *p = NULL, *q = NULL; p = q = b->p; q[0] = 0; }
    static void alias_buf_comma_assign(Buf *b) { Buf tmp = {0}; Buf *out = &tmp, *other = &tmp; other = &tmp, out = b; out->len = 0; }
    static void alias_buf_loop_backedge(Buf *b) { Buf tmp = {0}; Buf *out = &tmp; for (int i = 0; i < 2; i++) { out->len = 0; out = b; } }
    static void alias_buf_for_step_kill(Buf *b) { Buf tmp = {0}; Buf *out = b; for (int i = 0; i < 2; out = &tmp) { out->len = 0; } }
    static void alias_buf_cond_comma_kill(Buf *b, int flag) { Buf tmp = {0}; Buf *out = b; if (flag) (void)0, out = &tmp; out->len = 0; }
    static void alias_buf_comma_write_then_kill(Buf *b) { Buf tmp = {0}; Buf *out = b; out->len = 0, out = &tmp; }
    static void alias_ptr_comma_write_then_kill(Buf *b) { char scratch[16]; char *p = b->p; p[0] = 0, p = scratch; }
    static void alias_buf_goto_backedge(Buf *b, int n) { Buf tmp = {0}; Buf *out = &tmp; again: out->len = 0; out = b; if (--n > 0) goto again; }
    static void alias_buf_for_header_cycle(Buf *b) { Buf tmp = {0}; Buf *out = &tmp, *next = &tmp; for (int i = 0; i < 2; out = next, ++i) { out->len = 0; next = b; } }
    static void alias_buf_for_decl_header_cycle(Buf *b) { Buf tmp = {0}; Buf *next = &tmp; for (Buf *out = &tmp; 1; out = next) { out->len = 0; next = b; } }
    static void alias_ptr_for_init_then_body_reacquire(Buf *b) { char scratch[16]; char *out = b->p; for (out = scratch; out != NULL; ) { out[0] = 'x'; out = b->p; } }
    static void alias_buf_in_decl_init(Buf *b) { Buf tmp = {0}; Buf *out = &tmp; char *p = (out = b)->p; (void)p; out->len = 0; }
    static void alias_ptr_in_decl_init(Buf *b) { char scratch[16]; char *p = scratch; Buf *out = (p = b->p, b); (void)out; p[0] = 0; }
    static void alias_nested_for_step(Buf *b, int flag) { Buf tmp = {0}; Buf *out = &tmp, *next = &tmp; if (flag) { for (int i = 0; i < 2; out = next) { out->len = 0; next = b; } } }
    static void alias_goto_and_for_step(Buf *b) { Buf tmp = {0}; Buf *out = &tmp; for (int i = 0; i < 2; out = b) { out->len = 0; } if (0) goto done; done:; }
    static void alias_goto_braceless_for(Buf *b, int n) { Buf tmp = {0}; Buf *out = &tmp; again:; for (int i = 0; i < 1; i++) out->len = 0; out = b; if (--n > 0) goto again; }
    static void alias_buf_ifdef_kill(Buf *b) {
      Buf tmp = {0}; Buf *out = b;
    #ifdef FOO
      out = &tmp;
    #endif
      out->len = 0;
    }
    static void alias_buf_goto_kill(Buf *b, int c) {
      Buf tmp = {0}; Buf *out = b;
      if (c) goto skip;
      out = &tmp;
    skip:
      out->len = 0;
    }
    static void readonly_for_init_scratch(Buf *b) {
      char scratch[16];
      char *out = b->p;
      for (out = scratch; out == scratch; ) { out[0] = 'x'; break; }
    }
    static void alias_for_shadow_buf(Buf *b) {
      Buf tmp = {0};
      for (Buf *b = &tmp; b->len;) { break; }
      b->len = 0;
    }
    static void alias_for_shadow_ptr(Buf *b) {
      char scratch[16];
      char *p = b->p;
      for (char *p = scratch; *p; p++) { *p = 'x'; }
      p[0] = 'y';
    }
    static void alias_for_shadow_braceless(Buf *b) {
      Buf tmp = {0};
      for (Buf *b = &tmp; b->len;) ;
      b->len = 0;
    }
    static void alias_ternary_comma_embed(Buf *b, int choose) {
      Buf tmp = {0};
      Buf *out = &tmp;
      (void)(out = choose ? (void)0, b : &tmp);
      out->len = 0;
    }
    static void alias_ternary_plain_embed(Buf *b, int choose) {
      Buf tmp = {0};
      Buf *out = &tmp;
      (void)(out = choose ? b : &tmp);
      out->len = 0;
    }
    static void alias_subscript_comma_ptr(Buf *b) {
      char *p = 0;
      (p = &b->p[(void)0, 0]);
      p[0] = 0;
    }
    static void alias_subscript_paren_comma_ptr(Buf *b) {
      char *p = 0;
      (p = &b->p[((void)0, 0)]);
      p[0] = 0;
    }
    static void readonly_embed_assign_boundary(Buf *b) {
      Buf tmp = {0};
      Buf *out = &tmp;
      char *p = (out = &tmp, b->p);
      (void)p;
      out->len = 0;
    }
    static void readonly_embed_ptr_boundary(Buf *b) {
      char scratch[16];
      char *p = scratch;
      Buf *out = (p = scratch, b);
      (void)out;
      p[0] = 0;
    }
    static void readonly_comma_discarded_buf_p(Buf *b) {
      char scratch[16];
      Buf tmp = {.p = scratch};
      char *p = ((void)b, &tmp)->p;
      p[0] = 0;
    }
    static void readonly_subscript_index_decl(Buf *b) {
      char scratch[256];
      char *p = &scratch[(unsigned char)b->p[0]];
      p[0] = 0;
    }
    static void readonly_subscript_index_assign(Buf *b) {
      char scratch[256];
      char *p = 0;
      p = &scratch[(unsigned char)b->p[0]];
      p[0] = 0;
    }
    static void readonly_subscript_comma_decl(Buf *b) {
      char scratch[16];
      char *p = &scratch[(void)b->p, 0];
      p[0] = 0;
    }
    static void readonly_subscript_comma_assign(Buf *b) {
      char scratch[16];
      char *p = 0;
      p = &scratch[(void)b->p, 0];
      p[0] = 0;
    }
    static void readonly_for_shadow_outer_tmp(Buf *b) {
      Buf tmp = {0};
      Buf *out = &tmp;
      for (Buf *out = b; out->len;) { break; }
      out->len = 0;
    }
    static void readonly_reassigned_aliases(Buf *b) {
      Buf tmp = {0};
      Buf *out = b;
      out = &tmp;
      out->len = 0;
      char scratch[16];
      char *p = b->p;
      p = scratch;
      p[0] = 0;
    }
    static void readonly_aliases(Buf *b) {
      Buf *hb = NULL, *ob = hb ? hb : b;
      const char *p = ob->p;
      const  char *p2 = b->p;
      const unsigned char *u = (const unsigned char *)b->p;
      if (p && p2 && u && *p == 120) buf_puts(ob, "ok");
    }
    static void readonly_scan_loop(Buf *b) { char *p = b->p; int n = 0; while (p && *p) { if (*p++ == '\\n') n++; } }
    static void readonly_cmp_and_copy(Buf *b) {
      Buf tmp = {0}; Buf *c = &tmp;
      if (c == b) return;
      c->len = 0;
      char scratch[16]; char *p = scratch;
      if (p == b->p) return;
      p[0] = 0;
      char *copy = sp_xstrdup(b->p);
      copy[0] = 'A';
    }
  C
  File.binwrite(File.join(dir, "src/codegen.c"), cg_src)
  expected_passes = %w[
    new_text_cleanup rebuild_output attr_trim struct_shift after_semi after_brace
    alias_buf alias_buf_comma alias_ptr alias_ptr_comma alias_ptr_after_cast
    alias_buf_write_before_reassign alias_buf_cond_reassign alias_buf_chained
    alias_ptr_chained alias_buf_comma_assign alias_buf_loop_backedge
    alias_buf_for_step_kill alias_buf_cond_comma_kill
    alias_buf_comma_write_then_kill alias_ptr_comma_write_then_kill
    alias_buf_goto_backedge alias_buf_for_header_cycle
    alias_buf_for_decl_header_cycle alias_ptr_for_init_then_body_reacquire
    alias_buf_in_decl_init alias_ptr_in_decl_init alias_nested_for_step
    alias_goto_and_for_step alias_goto_braceless_for alias_buf_ifdef_kill
    alias_buf_goto_kill alias_for_shadow_buf alias_for_shadow_ptr
    alias_for_shadow_braceless alias_ternary_comma_embed
    alias_ternary_plain_embed alias_subscript_comma_ptr
    alias_subscript_paren_comma_ptr
  ].sort
  got_passes = find_text_rewrite_passes(strip_c(splice_c(cg_src))).sort
  ok(got_passes == expected_passes,
     "find_text_rewrite_passes classifies every fixture by identity (missing=#{expected_passes - got_passes}, extra=#{got_passes - expected_passes})")
  _, err, st = run_kpi("--root", dir)
  ok(!st.success? && err.include?("cg_text_passes: #{expected_passes.size} > ceiling 0"),
     "cg_text_passes detects all #{expected_passes.size} rewrite fixtures while ignoring read-only fixtures (#{err})")

  # Conditional brace layouts that leave unbalanced braces must fail cleanly rather than returning 0.
  File.binwrite(File.join(dir, "src/codegen.c"), <<~C)
    #if FEATURE
    static void review_take_back(Buf *body) {
    #else
    static void review_take_back(Buf *body) {
    #endif
      body->len = 0;
    }
  C
  _, err, st = run_kpi("--root", dir)
  ok(!st.success? && err.include?("FAIL cg_text_passes: cannot parse src/codegen.c"),
     "cg_text_passes fails explicitly on unbalanced conditional brace layouts (#{err})")
end

# --base: only what the change adds is judged, and over a ceiling only.
Dir.mktmpdir("spinel-arch-kpi-base-") do |dir|
  git = ->(*a) { system("git", "-C", dir, "-c", "user.email=t@local", "-c", "user.name=t", "-c", "commit.gpgsign=false", *a, out: File::NULL) or raise "git #{a.first} failed" }
  call = ->(n) { "void f(Compiler *c, int x) {\n#{"  (void)comp_ntype(c, x);\n" * n}}\n" }
  put = lambda do |path, text|
    File.binwrite(File.join(dir, path), text)
    git.("add", path)
  end
  ceiling = ->(n) { File.binread(File.join(dir, "tools/arch_kpi.baseline")).sub(/^(cg_comp_ntype\s+)\d+/, "\\1#{n}") }
  %w[src tools].each { |d| FileUtils.mkdir_p(File.join(dir, d)) }
  git.("init", "-q", "-b", "master")
  put.("src/codegen_a.c", call.(2))
  put.("src/codegen_b.c", "int b;\n")
  run_kpi("--root", dir, "--update")
  put.("tools/arch_kpi.baseline", ceiling.(3))
  git.("commit", "-q", "-m", "base")
  staged = -> { run_kpi("--root", dir, "--staged", "--base", "HEAD") }

  put.("src/codegen_b.c", call.(1))
  _, err, st = staged.()
  ok(st.success? && err.include?("cg_comp_ntype: this change adds 1 (src/codegen_b.c +1), 3 of 3") && !err.include?("FAIL"),
     "--base warns of what a change adds within the ceiling (#{err})")
  put.("src/codegen_b.c", call.(2))
  _, err, st = staged.()
  ok(!st.success? && err.include?("FAIL cg_comp_ntype: this change adds 2 (src/codegen_b.c +2), 4 of 3"), "--base refuses a change that goes over the ceiling (#{err})")
  put.("src/codegen_a.c", "int a;\n")
  _, err, st = staged.()
  ok(st.success? && err.empty?, "--base is silent where a call moves to another file (#{err})")
  put.("src/codegen_a.c", call.(2))
  git.("commit", "-q", "-m", "master goes over its ceiling")
  put.("src/codegen_c.c", "int c;\n")
  _, err, st = staged.()
  ok(st.success? && err.empty?, "--base passes an unrelated change on a tree over its ceiling (#{err})")
  put.("src/codegen_c.c", call.(1))
  _, _, st = staged.()
  ok(!st.success?, "--base refuses a change that adds to a count already over its ceiling")
  put.("tools/arch_kpi.baseline", ceiling.(5))
  _, err, st = staged.()
  ok(st.success? && err.include?("ceiling of cg_comp_ntype raised 3 -> 5"), "--base warns of a raised ceiling (#{err})")
  git.("reset", "-q", "--hard", "HEAD")

  # A merge of a master over its ceiling: what it brings is there on one side.
  git.("switch", "-q", "-c", "side", "HEAD~1")
  put.("src/codegen_d.c", "int d;\n")
  git.("commit", "-q", "-m", "side")
  git.("merge", "-q", "--no-commit", "--no-ff", "master")
  _, _, one = staged.()
  _, err, two = run_kpi("--root", dir, "--staged", "--base", "HEAD", "--base", "MERGE_HEAD")
  ok(!one.success? && two.success? && err.empty?, "--base for each side passes a merge that adds nothing itself (#{err})")
  _, err, st = run_kpi("--root", dir, "--base", "HEAD")
  ok(!st.success? && err.include?("needs --staged or --rev"), "--base alone is refused")
end

exit($failed ? 1 : 0)
