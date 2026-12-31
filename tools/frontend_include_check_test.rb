#!/usr/bin/env ruby
# frozen_string_literal: true
# Unit tests for tools/frontend_include_check.rb.
require "fileutils"
require "open3"
require "rbconfig"
require "tmpdir"

SCRIPT = File.expand_path("frontend_include_check.rb", __dir__)
GIT_ENV = {
  "GIT_DIR" => nil,
  "GIT_WORK_TREE" => nil,
  "GIT_COMMON_DIR" => nil,
  "GIT_INDEX_FILE" => nil,
  "GIT_OBJECT_DIRECTORY" => nil,
  "GIT_ALTERNATE_OBJECT_DIRECTORIES" => nil,
}.freeze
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

def run_check(root, *args, env: GIT_ENV)
  Open3.capture3(env, RbConfig.ruby, SCRIPT, "--root", root, *args)
end

def git_ok!(dir, *args)
  out, err, st = Open3.capture3(GIT_ENV, "git", "-C", dir, *args)
  raise "git #{args.join(' ')} failed in #{dir}: #{err}#{out}" unless st.success?
end

def write_file(path, content)
  FileUtils.mkdir_p(File.dirname(path))
  File.binwrite(path, content)
end

Dir.mktmpdir("frontend-include-test") do |dir|
  # 1. Clean tree: codegen files may include codegen headers; listed non-codegen edge passes;
  #    commented-out includes are ignored.
  write_file("#{dir}/src/codegen.c", <<~C)
    #include "codegen_internal.h"
    #include "codegen_poly.h"
  C
  write_file("#{dir}/src/main.c", <<~C)
    #include "codegen.h"
  C
  write_file("#{dir}/src/analyze_clean.c", <<~C)
    /* #include "codegen_internal.h" */
    // #include "codegen_poly.h"
    #include "analyze.h"
  C
  write_file("#{dir}/tools/frontend_include.allow", <<~ALLOW)
    # comment
    src/main.c codegen.h CLI driver entry point
  ALLOW

  out, err, st = run_check(dir)
  assert(st.success?, "clean tree passes (err=#{err})")
  assert(out.include?("pass (1 tracked edge across 1 files)"), "clean summary printed (out=#{out})")

  # 2. Unlisted reverse include fails with actionable diagnostic.
  write_file("#{dir}/src/analyze_bad.c", <<~C)
    #include "analyze.h"
    #include "codegen_internal.h"
  C
  _out, err, st = run_check(dir)
  assert(!st.success?, "unlisted non-codegen include fails")
  assert(err.include?("src/analyze_bad.c:2: non-codegen file includes codegen_internal.h"), "names offending file/line/header (err=#{err})")

  # 3. Unlisted header-to-header reverse include also fails.
  FileUtils.rm("#{dir}/src/analyze_bad.c")
  write_file("#{dir}/src/analyze_bad.h", <<~C)
    #include "codegen_poly.h"
  C
  _out, err, st = run_check(dir)
  assert(!st.success?, "unlisted non-codegen .h include fails")
  assert(err.include?("src/analyze_bad.h:1: non-codegen file includes codegen_poly.h"), "names offending header (err=#{err})")
  FileUtils.rm("#{dir}/src/analyze_bad.h")

  # 3b. Unlisted codegen -> analyze_internal.h include fails.
  write_file("#{dir}/src/codegen_bad.c", <<~C)
    #include "codegen_internal.h"
    #include "analyze_internal.h"
  C
  _out, err, st = run_check(dir)
  assert(!st.success?, "unlisted codegen -> analyze_internal.h include fails")
  assert(err.include?("src/codegen_bad.c:2: codegen file includes analyze_internal.h"), "names offending codegen file (err=#{err})")
  write_file("#{dir}/tools/frontend_include.allow", <<~ALLOW)
    src/main.c codegen.h CLI driver entry point
    src/codegen_bad.c analyze_internal.h Legacy edge
  ALLOW
  out, err, st = run_check(dir)
  assert(st.success?, "listed codegen -> analyze_internal.h edge passes (err=#{err})")
  assert(out.include?("pass (2 tracked edges across 2 files)"), "counts both directions (out=#{out})")
  FileUtils.rm("#{dir}/src/codegen_bad.c")

  # 4. Stale allowlist entry fails so allowlist shrinks monotonically.
  write_file("#{dir}/tools/frontend_include.allow", <<~ALLOW)
    src/main.c codegen.h CLI driver entry point
    src/analyze_clean.c codegen_internal.h Old removed edge
  ALLOW
  _out, err, st = run_check(dir)
  assert(!st.success?, "stale allowlist entry fails")
  assert(err.include?("stale entry src/analyze_clean.c codegen_internal.h"), "names stale entry (err=#{err})")

  # 5. Duplicate and malformed entries fail.
  write_file("#{dir}/tools/frontend_include.allow", <<~ALLOW)
    src/main.c codegen.h CLI driver entry point
    src/main.c codegen.h Duplicate
    bad_line
  ALLOW
  _out, err, st = run_check(dir)
  assert(!st.success?, "duplicate/malformed entries fail")
  assert(err.include?("duplicate entry for src/main.c -> codegen.h"), "reports duplicate (err=#{err})")
  assert(err.include?("malformed entry"), "reports malformed (err=#{err})")

  # 6. --staged and --rev modes read from git index / commit, isolated from
  #    inherited GIT_DIR / commit.gpgsign settings.
  write_file("#{dir}/tools/frontend_include.allow", "src/main.c codegen.h CLI driver\n")
  git_ok!(dir, "init", "-q")
  git_ok!(dir, "config", "user.email", "test@local")
  git_ok!(dir, "config", "user.name", "test")
  git_ok!(dir, "config", "commit.gpgsign", "false")
  git_ok!(dir, "add", ".")
  git_ok!(dir, "-c", "commit.gpgsign=false", "commit", "-q", "--no-gpg-sign", "-m", "init")

  # Modify working tree with violation, keep index/HEAD clean.
  write_file("#{dir}/src/analyze_clean.c", "#include \"codegen_internal.h\"\n")
  _out, err, st = run_check(dir, "--staged")
  assert(st.success?, "--staged ignores unstaged working-tree violation (err=#{err})")
  _out, err, st = run_check(dir, "--rev", "HEAD")
  assert(st.success?, "--rev HEAD ignores working-tree violation (err=#{err})")

  # Stage the violation -> --staged fails while --rev HEAD still passes.
  git_ok!(dir, "add", "src/analyze_clean.c")
  _out, err, st = run_check(dir, "--staged")
  assert(!st.success?, "--staged catches staged violation")
  _out, err, st = run_check(dir, "--rev", "HEAD")
  assert(st.success?, "--rev HEAD still clean after staging (err=#{err})")

  # 7. Inherited GIT_DIR pointing to a clean repo must not hide violations in --root B.
  Dir.mktmpdir("frontend-include-clean-repo") do |clean_dir|
    write_file("#{clean_dir}/src/main.c", "#include \"codegen.h\"\n")
    write_file("#{clean_dir}/tools/frontend_include.allow", "src/main.c codegen.h CLI driver\n")
    git_ok!(clean_dir, "init", "-q")
    git_ok!(clean_dir, "config", "user.email", "test@local")
    git_ok!(clean_dir, "config", "user.name", "test")
    git_ok!(clean_dir, "add", ".")
    git_ok!(clean_dir, "-c", "commit.gpgsign=false", "commit", "-q", "--no-gpg-sign", "-m", "clean")

    git_ok!(dir, "-c", "commit.gpgsign=false", "commit", "-q", "--no-gpg-sign", "-m", "bad")
    polluted_env = GIT_ENV.merge("GIT_DIR" => File.join(clean_dir, ".git"))
    _out, err, st = run_check(dir, "--staged", env: polluted_env)
    assert(!st.success? && err.include?("src/analyze_clean.c:1:"), "--staged ignores inherited GIT_DIR (err=#{err})")
    _out, err, st = run_check(dir, "--rev", "HEAD", env: polluted_env)
    assert(!st.success? && err.include?("src/analyze_clean.c:1:"), "--rev HEAD ignores inherited GIT_DIR (err=#{err})")
  end

  # Restore clean analyze_clean.c for syntax & nested-path checks.
  write_file("#{dir}/src/analyze_clean.c", "#include \"analyze.h\"\n")

  # 8. C line splicing & multiline comments inside #include directives.
  write_file("#{dir}/src/analyze_multiline.c", <<~C)
    #include "analyze.h"
    #include /* comment
     */ "codegen_probe.h"
  C
  _out, err, st = run_check(dir)
  assert(!st.success? && err.include?("src/analyze_multiline.c:2: non-codegen file includes codegen_probe.h"),
         "catches multiline-comment #include at original line (err=#{err})")
  FileUtils.rm("#{dir}/src/analyze_multiline.c")

  write_file("#{dir}/src/analyze_spliced.c", <<~'C')
    #include "analyze.h"
    // continued comment \
    #include "codegen_ignored.h"
    #include \
    "codegen_spliced.h"
  C
  _out, err, st = run_check(dir)
  assert(!st.success? && err.include?("src/analyze_spliced.c:4: non-codegen file includes codegen_spliced.h") &&
         !err.include?("codegen_ignored.h"),
         "splices backslash-newline before comments and preserves line numbers (err=#{err})")
  FileUtils.rm("#{dir}/src/analyze_spliced.c")

  # 9. Nested sources under src/ are scanned in working-tree, --staged, and --rev modes.
  write_file("#{dir}/src/nested/probe.c", "#include \"../codegen_probe.h\"\n")
  _out, err, st = run_check(dir)
  assert(!st.success? && err.include?("src/nested/probe.c:1: non-codegen file includes codegen_probe.h"),
         "working-tree mode catches nested src/ include (err=#{err})")
  git_ok!(dir, "add", "src/analyze_clean.c", "src/nested/probe.c")
  _out, err, st = run_check(dir, "--staged")
  assert(!st.success? && err.include?("src/nested/probe.c:1: non-codegen file includes codegen_probe.h"),
         "--staged mode catches nested src/ include (err=#{err})")
  git_ok!(dir, "-c", "commit.gpgsign=false", "commit", "-q", "--no-gpg-sign", "-m", "nested")
  _out, err, st = run_check(dir, "--rev", "HEAD")
  assert(!st.success? && err.include?("src/nested/probe.c:1: non-codegen file includes codegen_probe.h"),
         "--rev mode catches nested src/ include (err=#{err})")

  # Allowlisting a nested path works consistently.
  write_file("#{dir}/tools/frontend_include.allow", <<~ALLOW)
    src/main.c codegen.h CLI driver
    src/nested/probe.c codegen_probe.h Nested fixture
  ALLOW
  _out, err, st = run_check(dir)
  assert(st.success?, "allowlist accepts nested src/ path (err=#{err})")

  # 10. Non-ASCII nested paths work in working-tree, --staged, and --rev modes
  #     both when unlisted and when allowlisted (Git quoting + binary key encoding).
  non_ascii = "src/nest\u00e9/probe.c"
  write_file("#{dir}/#{non_ascii}", "#include \"../codegen_probe.h\"\n")
  _out, err, st = run_check(dir)
  assert(!st.success? && err.b.include?("#{non_ascii}:1: non-codegen file includes codegen_probe.h".b),
         "working-tree mode catches non-ASCII nested include (err=#{err})")
  git_ok!(dir, "add", non_ascii)
  _out, err, st = run_check(dir, "--staged")
  assert(!st.success? && err.b.include?("#{non_ascii}:1: non-codegen file includes codegen_probe.h".b),
         "--staged mode catches non-ASCII nested include (err=#{err})")
  git_ok!(dir, "-c", "commit.gpgsign=false", "commit", "-q", "--no-gpg-sign", "-m", "non-ascii nested")
  _out, err, st = run_check(dir, "--rev", "HEAD")
  assert(!st.success? && err.b.include?("#{non_ascii}:1: non-codegen file includes codegen_probe.h".b),
         "--rev mode catches non-ASCII nested include (err=#{err})")

  write_file("#{dir}/tools/frontend_include.allow", <<~ALLOW)
    src/main.c codegen.h CLI driver
    src/nested/probe.c codegen_probe.h Nested fixture
    #{non_ascii} codegen_probe.h Non-ASCII nested fixture
  ALLOW
  _out, err, st = run_check(dir)
  assert(st.success?, "working-tree allowlist accepts non-ASCII nested path (err=#{err})")
  git_ok!(dir, "add", "tools/frontend_include.allow")
  _out, err, st = run_check(dir, "--staged")
  assert(st.success?, "--staged allowlist accepts non-ASCII nested path (err=#{err})")
  git_ok!(dir, "-c", "commit.gpgsign=false", "commit", "-q", "--no-gpg-sign", "-m", "allow non-ascii nested")
  _out, err, st = run_check(dir, "--rev", "HEAD")
  assert(st.success?, "--rev allowlist accepts non-ASCII nested path (err=#{err})")

  # 11. Hidden files and files under hidden directories are scanned in working-tree
  #     mode just as in Git modes.
  write_file("#{dir}/src/.hidden.c", "#include \"codegen.h\"\n")
  _out, err, st = run_check(dir)
  assert(!st.success? && err.include?("src/.hidden.c:1: non-codegen file includes codegen.h"),
         "working-tree mode catches hidden src/ file (err=#{err})")
  FileUtils.rm("#{dir}/src/.hidden.c")
  write_file("#{dir}/src/.hiddendir/probe.c", "#include \"../codegen_probe.h\"\n")
  _out, err, st = run_check(dir)
  assert(!st.success? && err.include?("src/.hiddendir/probe.c:1: non-codegen file includes codegen_probe.h"),
         "working-tree mode catches file inside hidden dir (err=#{err})")
  FileUtils.rm_rf("#{dir}/src/.hiddendir")

  # 12. Angle-bracket header names preserve `//` (not stripped as line comments)
  #     and `codegen` only matches the final path component (basename).
  write_file("#{dir}/src/analyze_angle.c", <<~C)
    #include "codegen/detail.h"
    #include <codegen/other.h> // trailing comment
    #include <nested//codegen_probe.h>
    #include<nested//codegen_nospace.h>
  C
  _out, err, st = run_check(dir)
  assert(!st.success? &&
         err.include?("src/analyze_angle.c:3: non-codegen file includes codegen_probe.h") &&
         err.include?("src/analyze_angle.c:4: non-codegen file includes codegen_nospace.h") &&
         !err.include?("detail.h") && !err.include?("other.h"),
         "preserves // in angle-bracket headers and matches basename only (err=#{err})")
  FileUtils.rm("#{dir}/src/analyze_angle.c")
  write_file("#{dir}/src/codegen_angle.c", "#include <nested//analyze_internal.h>\n")
  _out, err, st = run_check(dir)
  assert(!st.success? &&
         err.include?("src/codegen_angle.c:1: codegen file includes analyze_internal.h"),
         "preserves // in angle-bracket analyze_internal.h header (err=#{err})")
  FileUtils.rm("#{dir}/src/codegen_angle.c")
end

puts "frontend-include-check-test: #{$passed} passed, #{$failed} failed"
exit($failed == 0 ? 0 : 1)
