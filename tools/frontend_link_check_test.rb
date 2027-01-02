#!/usr/bin/env ruby
# frozen_string_literal: true
# Unit tests for tools/frontend_link_check.rb using real compiled .o files.
require "fileutils"
require "open3"
require "rbconfig"
require "tmpdir"

SCRIPT = File.expand_path("frontend_link_check.rb", __dir__)
CC = ENV["CC"] && !ENV["CC"].empty? ? ENV["CC"] : "cc"
$passed = 0
$failed = 0

def assert(cond, msg)
  if cond
    $passed += 1
  else
    $failed += 1
    warn "FAIL: #{msg}"
  end
end

def compile_obj(dir, name, src)
  cpath = File.join(dir, "#{name}.c")
  opath = File.join(dir, "obj", "#{name}.o")
  FileUtils.mkdir_p(File.dirname(opath))
  File.binwrite(cpath, src)
  cmd = CC.split + ["-c", cpath, "-o", opath]
  _out, err, st = Open3.capture3(*cmd)
  abort "compile failed for #{name}: #{err}" unless st.success?
end

def run_check(dir, *args)
  Open3.capture3(RbConfig.ruby, SCRIPT, "--root", dir, "--objdir", File.join(dir, "obj"), *args)
end

Dir.mktmpdir("frontend-link-test") do |dir|
  FileUtils.mkdir_p(File.join(dir, "tools"))

  # Build minimal frontend, codegen, and driver objects.
  compile_obj(dir, "codegen", <<~C)
    int codegen_program(void) { return 0; }
    int cg_legacy_helper(void) { return 1; }
    int cg_forbidden_helper(void) { return 2; }
  C
  compile_obj(dir, "main", <<~C)
    extern int codegen_program(void);
    int main(void) { return codegen_program(); }
  C
  compile_obj(dir, "analyze", <<~C)
    extern int cg_legacy_helper(void);
    int analyze_entry(void) { return cg_legacy_helper(); }
  C

  # 1. Clean allowlist passes; main.o -> codegen_program is excluded automatically.
  File.binwrite("#{dir}/tools/frontend_link.allow", "analyze.o cg_legacy_helper codegen.o\n")
  out, err, st = run_check(dir)
  assert(st.success?, "clean object set passes (err=#{err})")
  assert(out.include?("pass (1 tracked edge across 1 objects)"), "summary counts 1 edge (out=#{out})")

  # Replacement objects can coexist with both originals after bop-share-check-test.
  compile_obj(dir, "builtin_ops", "int operation(void) { return 1; }")
  %w[main builtin_ops].each do |obj|
    FileUtils.cp("#{dir}/obj/#{obj}.o", "#{dir}/obj/#{obj}-share-check.o")
  end
  _out, err, st = run_check(dir)
  assert(st.success?, "share-check replacements are not additional providers (err=#{err})")

  # 2. Raw extern reference from frontend to codegen fails immediately.
  compile_obj(dir, "analyze_bad", <<~C)
    extern int cg_forbidden_helper(void);
    int bad_entry(void) { return cg_forbidden_helper(); }
  C
  _out, err, st = run_check(dir)
  assert(!st.success?, "unlisted frontend -> codegen symbol edge fails")
  assert(err.include?("analyze_bad.o references codegen symbol `cg_forbidden_helper` (defined in codegen.o)"), "reports exact object/symbol/definer (err=#{err})")
  FileUtils.rm(File.join(dir, "obj/analyze_bad.o"))

  # 3. Stale allowlist entry fails so the allowlist shrinks monotonically, and
  #    a defining-object mismatch fails so allowlist metadata stays accurate.
  File.binwrite("#{dir}/tools/frontend_link.allow", "analyze.o cg_legacy_helper codegen_wrong.o\n")
  _out, err, st = run_check(dir)
  assert(!st.success?, "defining-object mismatch fails")
  assert(err.include?("defining object mismatch for analyze.o cg_legacy_helper (allowlist says codegen_wrong.o, actual codegen.o)"),
         "reports defining-object mismatch (err=#{err})")

  File.binwrite("#{dir}/tools/frontend_link.allow", <<~ALLOW)
    analyze.o cg_legacy_helper codegen.o
    analyze.o cg_removed_helper codegen.o
  ALLOW
  _out, err, st = run_check(dir)
  assert(!st.success?, "stale allowlist entry fails")
  assert(err.include?("stale entry analyze.o cg_removed_helper"), "reports stale entry (err=#{err})")

  # 4. Duplicate and malformed entries fail.
  File.binwrite("#{dir}/tools/frontend_link.allow", <<~ALLOW)
    analyze.o cg_legacy_helper codegen.o
    analyze.o cg_legacy_helper codegen.o
    not_valid
  ALLOW
  _out, err, st = run_check(dir)
  assert(!st.success?, "duplicate/malformed entries fail")
  assert(err.include?("duplicate entry for analyze.o -> cg_legacy_helper"), "reports duplicate (err=#{err})")
  assert(err.include?("malformed entry"), "reports malformed (err=#{err})")

  # 5. --update regenerates clean allowlist that passes.
  _out, err, st = run_check(dir, "--update")
  assert(st.success?, "--update succeeds (err=#{err})")
  _out, err, st = run_check(dir)
  assert(st.success?, "re-check after --update passes (err=#{err})")

  # 6. Explicit object manifest restricts the audit to live objects, ignoring
  #    stale retired .o files left in objdir, and fails on missing entries.
  compile_obj(dir, "codegen_retired", <<~C)
    int cg_retired_helper(void) { return 9; }
  C
  compile_obj(dir, "analyze_retired", <<~C)
    extern int cg_retired_helper(void);
    int retired_entry(void) { return cg_retired_helper(); }
  C
  manifest = %w[codegen.o main.o analyze.o].map { |o| File.join(dir, "obj", o) }
  out, err, st = Open3.capture3(RbConfig.ruby, SCRIPT, "--root", dir, "--", *manifest)
  assert(st.success?, "explicit manifest ignores stale retired objects (err=#{err})")
  assert(out.include?("pass (1 tracked edge across 1 objects)"), "manifest reports only live edges (out=#{out})")
  _out, err, st = Open3.capture3(RbConfig.ruby, SCRIPT, "--root", dir, "--", *manifest, File.join(dir, "obj/missing.o"))
  assert(!st.success? && err.include?("missing object file"), "manifest fails on missing object (err=#{err})")
  _out, err, st = Open3.capture3(RbConfig.ruby, SCRIPT, "--root", dir, "--")
  assert(!st.success? && err.include?("requires at least one object file"), "empty -- manifest fails closed (err=#{err})")
  _out, err, st = Open3.capture3(RbConfig.ruby, SCRIPT, "--root", dir, "--objdir", File.join(dir, "obj"), "--")
  assert(!st.success? && err.include?("cannot be combined"), "--objdir with -- fails closed (err=#{err})")
  non_obj = File.join(dir, "obj/not_an_obj.a")
  File.binwrite(non_obj, "")
  _out, err, st = Open3.capture3(RbConfig.ruby, SCRIPT, "--root", dir, "--", *manifest, non_obj)
  assert(!st.success? && err.include?("expected .o object file"), "manifest rejects non-.o file (err=#{err})")
  FileUtils.rm([File.join(dir, "obj/codegen_retired.o"), File.join(dir, "obj/analyze_retired.o"), non_obj])

  # 7. Weak undefined symbols (ELF w / v) are caught as reverse edges.
  fake_nm = File.join(dir, "fake_nm.sh")
  File.binwrite(fake_nm, <<~SH)
    #!/bin/sh
    shift; shift
    for f in "$@"; do
      base=$(basename "$f")
      echo "$base:"
      case "$base" in
        codegen.o)
          echo "codegen_program T 0 0"
          echo "cg_weak_fn T 0 0"
          echo "cg_weak_obj D 0 0"
          ;;
        analyze.o)
          echo "cg_weak_fn w"
          echo "cg_weak_obj v"
          ;;
      esac
    done
  SH
  File.chmod(0o755, fake_nm)
  File.binwrite("#{dir}/tools/frontend_link.allow", "")
  _out, err, st = Open3.capture3(RbConfig.ruby, SCRIPT, "--root", dir, "--nm", fake_nm, "--", *manifest)
  assert(!st.success?, "weak undefined references fail when unlisted")
  assert(err.include?("analyze.o references codegen symbol `cg_weak_fn` (defined in codegen.o)"), "catches weak w ref (err=#{err})")
  assert(err.include?("analyze.o references codegen symbol `cg_weak_obj` (defined in codegen.o)"), "catches weak v ref (err=#{err})")
end

puts "frontend-link-check-test: #{$passed} passed, #{$failed} failed"
exit($failed == 0 ? 0 : 1)
