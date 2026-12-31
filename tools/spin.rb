# spin -- the Spinel project tool (M0: new/init/build/run/test/clean,
# path dependencies only, no network, no lockfile). Usage: docs/spin.md;
# design record: docs/internals/spin.md.

require_relative "spin/toml"
require "tmpdir"
require "spin_version"   # build/spin_version.rb: the release and revision this spin was built from

$spin_hasher = ""   # memoized content-hasher command (native_hasher)
$spin_verbose = ENV["SPIN_VERBOSE"].to_s != ""   # --verbose / SPIN_VERBOSE=1
# newline-packed paths of .c files native_sources recognised as spinel's own
# output and left out of the build; reported once per package (#4362)
$spin_emitted_c = ""
# newline-packed paths of .c files in the package tree that `sources` does not
# name, and of `sources` entries that matched nothing; both are reported once
# per package (#4362)
$spin_undeclared_c = ""
$spin_empty_source_glob = ""
                                                  # makes run_command print the
                                                  # command before exec'ing it

# Wrap one external command. Returns true on exit 0, false on non-zero
# exit, raises on exec failure (Errno::ENOENT, etc.). Every external
# exec in this file goes through here so a single flag -- or env var --
# turns on command echoing, and so a future refactor (capture output,
# parallelize, dry-run) has one site to touch.
#
# Implementation: Process.spawn("/bin/sh", "-c", cmd) plus a
# Process.waitpid2 for the exit status. The shell wrapper handles the
# multi-token cmd string (paths, flags) without us writing a quote
# parser, and is portable: CRuby's `system(cmd)` runs the same command
# via /bin/sh, and spinel's AOT runtime routes the codegen-emitted
# spawn through its own fork/exec with the same shell semantics.
#
# When called with `text:` the child's stderr is also accumulated into
# the given String (line by line, on a background thread that writes
# each line to $stderr so it still streams live to the operator). This
# is what compile()'s "cannot load such file" diagnostic needs: the
# live stream from run_command, plus the captured text for the hint
# check afterwards. Other call sites pass nothing and get the plain
# status.
def run_command(cmd, text: nil)
  $stderr.puts cmd if $spin_verbose
  if text.nil?
    pid = Process.spawn("/bin/sh", "-c", cmd)
    _, status = Process.waitpid2(pid)
    return status.success?
  end
  rd, wr = IO.pipe
  pid = Process.spawn("/bin/sh", "-c", cmd, :err => wr)
  wr.close
  cap = Thread.new do
    while (line = rd.gets)
      $stderr.write line
      text << line
    end
  end
  _, status = Process.waitpid2(pid)
  rd.close
  cap.join
  status.success?
end

SPIN_USAGE = <<USAGE
usage: spin <command> [args]
  new <name> [--lib]   scaffold an application (or a library with --lib)
  init                 write a spin.toml into the current directory
  add <name> [--version C | --git URL [--ref R] | --path DIR]
                       [--features A,B]  add + lock
  search [term]        find packages in the index (name, latest, repo)
  remove <name>        drop a dependency + relock
  lock | fetch | vendor  resolve deps / warm the cache / copy into vendor/
  build [target..] [-- flags]
                       build bin/ executables into build/bin/
                       (--debug / -g: debuggable -O0 build for lldb/gdb;
                        also SPIN_DEBUG=1; applies to build/run/test)
  run [target] [-- a]  build, then run one executable
  test [file..] [-- flags]
                       build and run test/*.rb against expectations
                       (build and test pass the flags after `--` to the
                        compiler, such as --int-overflow=wrap)
  trust <name>         always allow <name>'s declared native build steps
                       (one run: --allow-native-build on build/run/test/flags,
                        or SPIN_ALLOW_NATIVE_BUILD=1)
  clean                remove build/
  flags                print the compiler flags this project implies, for a
                       build driven from outside spin (Makefile, script)
  flags --deps         print the toolchain files that build, to list as
                       prerequisites: without them a rule is "up to date"
                       after the compiler or its runtime changed
  ext new <name>       scaffold a CRuby extension gem (Ruby kernel -> .so)
  ext build            emit the kernel C + shim into ext/ and vendor the runtime
  ext test             differential: each case through the pure AND compiled path
  list [--json]        resolved dependency set (name, version, source)
  tree [--json]        dependency tree from this package
  publish [--direct]   validate + test, then submit this release to the index
  install [name..]     build and copy bin/ executables to ~/.local/bin
                       (--prefix DIR, --uninstall)
  pack [name] [--out DIR]
                       write a directory that builds the program from C
                       alone (generated C, runtime, native packages, Makefile)
  <command> --help     this text; no command runs
USAGE

def spin_die(msg)
  $stderr.puts "spin: #{msg}"
  exit 1
end

# A dependency's name and version become directory names under the cache and
# vendor/packages, which spin removes and writes, and stand in commands: a
# released version spells letters, digits and _ . + - alone.
def path_part?(s)
  s.each_char do |c|
    ok = (c >= "a" && c <= "z") || (c >= "A" && c <= "Z") || (c >= "0" && c <= "9") ||
         c == "_" || c == "." || c == "+" || c == "-"
    return false unless ok
  end
  true
end

# a version may spell "~" too, where no shell reads it as a home directory
def version_part?(v)
  !v.start_with?("~") && path_part?(v.tr("~", "_"))
end

# One word of the compile flags, which `spin build` hands a shell and `spin
# flags` prints for a $(...) that splits on blanks and reads no quotes: a
# path is quoted only when the shell would read it otherwise.
def flag_word(s)
  s.each_char do |c|
    return sh_single_quote(s) if " \t\n|&;<>()$`\\\"'*?[".include?(c)
  end
  s.start_with?("~") || s.start_with?("#") ? sh_single_quote(s) : s
end

# The compiler puts a link input between double quotes in its cc command,
# where these still run or end the word.
def link_input(s)
  s.each_char do |c|
    spin_die("a link input may not contain $, a backquote, a quote or a backslash: " + s) if "$`\"\\".include?(c)
  end
  s
end

# A [[build]] exclude split into patterns as the shell split it: at blanks,
# quotes and backslashes taken off, a quoted character no longer a pattern.
def exclude_words(g)
  words = []
  w = String.new
  quote = ""
  escaped = false
  g.each_char do |c|
    if escaped || (quote != "" && c != quote)
      w << "\\" << c
      escaped = false
    elsif c == quote
      quote = ""
    elsif c == "\\"
      escaped = true
    elsif c == "'" || c == "\""
      quote = c
    elsif c == " " || c == "\t"
      words.push(w) if w != ""
      w = String.new
    else
      w << c
    end
  end
  words.push(w) if w != ""
  words
end

# Whether the braces of a pattern pair up. (Dir.glob here does not return
# from one that does not.)
def braces_paired?(w)
  depth = 0
  escaped = false
  w.each_char do |c|
    if escaped
      escaped = false
    elsif c == "\\"
      escaped = true
    elsif c == "{"
      depth += 1
    elsif c == "}"
      depth -= 1
      return false if depth < 0
    end
  end
  depth == 0
end

# A run of stars is one "*", as to sh: a "**" would recurse in Dir.glob.
def collapse_stars(w)
  out = String.new
  escaped = false
  star = false
  w.each_char do |c|
    if c == "*" && !escaped
      out << c unless star
      star = true
    else
      out << c
      star = false
    end
    escaped = !escaped && c == "\\"
  end
  out
end

# What an entry's excludes match under dir, as paths in it; the key's hash and
# the removal in the scratch copy both go by this list. spin expands the
# patterns itself: a match counts only when the directory holding it is, by
# realpath, inside dir. Dot-entries are left out of both already.
def excluded_paths(name, dir, excludes, scratch)
  top = File.realpath(dir)
  found = {}
  excludes.split("\n").each do |g|
    exclude_words(g).each do |w|
      # the key and the copy read ".." from two places
      if w.gsub("\\", "").tr("{},", "///").split("/").include?("..")
        spin_die("[[build]] exclude of #{name} may not leave the workdir, and may not have \"..\": #{g}")
      end
      w = w.gsub("{", "\\{").gsub("}", "\\}") unless braces_paired?(w)
      Dir.glob(collapse_stars(w), base: dir).each do |m|
        m = m[0..-2].to_s while m.length > 1 && m.end_with?("/")
        last = File.basename(m)
        next if last == "." || last == ".."
        path = m.start_with?("/") || (EXEEXT != "" && m[1] == ":") ? m : File.join(dir, m)
        next unless File.exist?(path) || File.symlink?(path)
        # "*/" matches directories; a link to one is left, as sh's rm left it
        next if w.end_with?("/") && File.symlink?(path)
        holder = File.realpath(File.dirname(path))
        unless holder == top || holder.start_with?(top + "/")
          via = link_on_the_way(dir, m)
          system("rm -rf " + sh_word(dir)) if scratch
          spin_die("[[build]] exclude of #{name} may not leave the workdir: #{g}" + via)
        end
        next if m.split("/").any? { |part| part.start_with?(".") && part != "." && part != ".." }
        found[File.join(holder, last)[(top.length + 1)..-1].to_s] = true
      end
    end
  end
  found
end

# (a workdir's read-only directory is copied as one, and rm cannot empty it;
# find does not follow links, and the files keep their modes)
def dirs_writable(dir)
  system("find " + sh_word(dir) + " -type d ! -perm -200 -exec chmod u+w {} +")
end

def remove_scratch(scratch)
  dirs_writable(scratch) if File.directory?(scratch) && !File.symlink?(scratch)
  system("rm -rf " + sh_word(scratch))
end

# (a command line has a length limit, so the paths go in batches)
def remove_excluded(name, scratch, rels)
  words = []
  size = 0
  rels.each_with_index do |rel, i|
    word = sh_word(File.join(scratch, rel))
    words.push(word)
    size += word.bytesize + 1
    next unless words.length == 200 || size >= 30000 || i == rels.length - 1
    system("rm -rf -- " + words.join(" ")) || spin_die("native build: #{name}: cannot remove the excluded files")
    words = []
    size = 0
  end
end

# a line of find's "./a/b" list that is, or is under, an excluded path
def excluded_file?(gone, file)
  rel = file[2..-1].to_s
  while rel != "" && rel != "."
    return true if gone.key?(rel)
    rel = File.dirname(rel)
  end
  false
end

# the link a match went through, for the message; "" when there is none
def link_on_the_way(scratch, match)
  at = ""
  match.split("/")[0..-2].to_a.each do |part|
    at = at == "" ? part : at + "/" + part
    return " (" + at + " is a link that leads out)" if File.symlink?(File.join(scratch, at))
  end
  ""
end

# a relative path that stays under the directory it is joined to; ".." is not
# allowed even where it comes back, as the path is used as it is written
def stays_inside?(p)
  # Windows' absolute and drive paths; File.join would not keep them inside
  return false if EXEEXT != "" && (p.start_with?("/") || p.start_with?("\\") || p.include?(":"))
  parts = (EXEEXT == "" ? p : p.gsub("\\", "/")).split("/").reject { |x| x == "" || x == "." }
  !parts.empty? && !parts.include?("..")
end

# --- project discovery -------------------------------------------------------

def find_root(dir)
  d = dir
  while true
    return d if File.exist?(File.join(d, "spin.toml"))
    up = File.expand_path("..", d)
    return "" if up == d
    d = up
  end
end

# `command -v` for one name, without a shell: the PATH entry that would run.
# mkdir -p for one path, without a shell.
def mkdir_p_path(path)
  acc = path.start_with?("/") ? "/" : ""
  path.split("/").each do |seg|
    next if seg == ""
    acc = acc == "/" ? "/" + seg : (acc == "" ? seg : File.join(acc, seg))
    Dir.mkdir(acc) unless Dir.exist?(acc)
  end
  nil
end

# Searches PATH the way the shell does, so the answer is the file the shell
# ran. An empty component -- a leading or trailing ":", or "::" -- names the
# current directory. The search used to skip it, so with PATH=":/usr/local/bin"
# the shell ran ./spin while which("spin") answered /usr/local/bin/spin, and
# spinel_bin took the compiler beside the wrong spin. The -1 keeps a trailing
# empty component, which split drops otherwise.
def which(name)
  ENV["PATH"].to_s.split(":", -1).each do |dir|
    dir = "." if dir == ""
    cand = File.join(dir, name)
    return cand if File.file?(cand) && File.executable?(cand)
  end
  ""
end

# What a program's file name ends in: ".exe" on native Windows, "" elsewhere.
EXEEXT = RbConfig::CONFIG["EXEEXT"].to_s

# A directory from the environment as spin passes it on: a Windows one with
# slashes, as a link input may not contain a backslash.
def env_dir(d)
  EXEEXT == "" ? d : d.gsub("\\", "/")
end

# Where a file goes that a shell command writes and spin reads, by a name both
# take alike. On native Windows "/tmp" is %TEMP% to a program and another
# directory to MSYS2's sh, so what the command wrote was never found.
def shared_tmp
  EXEEXT == "" ? "/tmp" : Dir.tmpdir
end

def spinel_bin
  # spin ships beside the compiler: <dir-of-$0>/spinel. It has to be an
  # executable FILE: a checkout of the compiler repo cloned next to the project
  # is a DIRECTORY of that name, and File.exist? said yes to it -- spin then
  # tried to run the directory ("Permission denied", or "is a directory" on
  # macOS) instead of falling through to the installed binary (#3407).
  #
  # Run through PATH, $0 is the bare name "spin" with no directory, and
  # expand_path read it as a file in the current directory: the sibling was
  # never found, and the "spinel" fallback below is a name, not a file, so
  # File.exist?/File.mtime on it answered nothing. The freshness bound of
  # `spin test` (#3202) then left the compiler out, and after a compiler
  # upgrade every test binary the old compiler built was reused as "(cached)":
  # a green run that tested nothing new. Look $0 up on PATH as the shell did.
  me = $0
  if !me.include?("/")
    found = which(me)
    me = found if found != ""
  end
  me = File.expand_path(me)
  cand = File.join(File.expand_path("..", me), "spinel" + EXEEXT)
  if File.file?(cand) && File.executable?(cand)
    # Realpath: a symlinked install (e.g. /home/user/bin/spin ->
    # /home/user/spinel/bin/spin) has $0 resolve to the symlink path; without
    # realpath, spinel_hdr_dir's <bin>/../lib probe walks from the symlink's
    # parent and misses the install tree's lib/.
    return File.symlink?(cand) ? File.realpath(cand) : cand
  end
  "spinel"  # PATH fallback
end

# the compiler build revision -- the parenthesised word of
# "spinel <release> (<sha>) [...]" -- "" when unknown; keys the R8 probe
# records, since two builds of one release differ only there
def spinel_rev
  f = sh_read(sh_word(spinel_bin) + " --version").split(" ")
  r = f.length >= 3 ? f[2] : ""
  r = r[1, r.length - 2] if r.length >= 2 && r[0] == "(" && r[r.length - 1] == ")"
  r == "unknown" ? "" : r
end


# A git URL as a manifest or SPIN_INDEX writes it, for git: the blanks at its
# ends dropped, and a leading "~/" the home directory. The word is quoted, so
# the shell does neither.
def git_url(url)
  u = url.strip
  u.start_with?("~/") ? ENV["HOME"].to_s + u[1..-1].to_s : u
end

# A git URL as it is compared: what git_url gives, less a "file://" before a
# path and the slashes at the end, which name the same repository.
def git_source(url)
  u = git_url(url)
  u = u[7..-1].to_s if u.start_with?("file:///")
  u = u[0..-2].to_s while u.length > 1 && u.end_with?("/")
  # a remote address (a URL, or user@host:path) names one repository with
  # and without ".git" on the usual hosts; a local path does not
  colon = u.index(":")
  slash = u.index("/")
  remote = colon != nil && (slash == nil || colon < slash) && !u.start_with?("file:")
  u = u[0..-5].to_s if remote && u.end_with?(".git")
  u
end

# --- index (M3) ----------------------------------------------------------------
# The index is a git repo, not a server (R5): packages/<name>.toml maps a name
# its repo plus [[release]] version/ref entries. Selection is MVS: the LOWEST
# release satisfying every constraint gathered for the package, so a build without
# a lock is still deterministic; spin.lock then pins the outcome.

def spin_index_url
  u = ENV["SPIN_INDEX"].to_s
  u == "" ? "https://github.com/matz/spin-index" : u
end

# Each index URL gets its own clone, so setting SPIN_INDEX never reads (or, for
# `publish --direct`, pushes to) a clone of another index. The default index
# keeps the plain "index" directory existing caches already use.
def index_cache_name(url)
  return "index" if url == "https://github.com/matz/spin-index"
  s = String.new   # appended below; a "" literal is frozen under spinel
  url.each_char do |c|
    ok = (c >= "a" && c <= "z") || (c >= "A" && c <= "Z") || (c >= "0" && c <= "9")
    s << (ok ? c : "-")
  end
  "index-" + s
end

def index_dir(offline)
  base = ENV["XDG_CACHE_HOME"].to_s
  base = File.join(ENV["HOME"].to_s, ".cache") if base == ""
  base = env_dir(base)
  Dir.mkdir(base) unless Dir.exist?(base)   # a fresh XDG_CACHE_HOME
  d = File.join(base, "spin")
  Dir.mkdir(d) unless Dir.exist?(d)
  url = spin_index_url
  d = File.join(d, index_cache_name(url))
  if Dir.exist?(File.join(d, ".git"))
    origin = sh_read("git -C " + sh_word(d) + " remote get-url origin")
    return d if origin == git_url(url)
    # Cloned from another index: before caches were per URL, "index" served
    # every SPIN_INDEX. It is only a cache, so it is replaced, never read.
    spin_die("--offline: the cached index is " + origin + ", not " + url + " (spin fetch online first)") if offline
    system("rm -rf " + sh_word(d))
  end
  spin_die("--offline: no cached index (spin fetch first)") if offline
  ok = system("git clone -q --depth 1 -- " + sh_word(git_url(url)) + " " + sh_word(d))
  spin_die("cannot clone the index: " + url) unless ok
  d
end

def index_refresh(offline)
  return if offline
  d = index_dir(false)
  system("git -C " + sh_word(d) + " pull -q --ff-only 2>/dev/null")  # offline-tolerant: stale is usable
end

# "1.2.3" <=> "1.10" as numeric components; missing parts are 0
def vcmp(a, b)
  pa = a.split(".")
  pb = b.split(".")
  n = pa.length > pb.length ? pa.length : pb.length
  i = 0
  while i < n
    x = i < pa.length ? pa[i].to_i : 0
    y = i < pb.length ? pb[i].to_i : 0
    return -1 if x < y
    return 1 if x > y
    i += 1
  end
  0
end

# constraint: "*"/"" (any), "~> X.Y(.Z)" (pessimistic), ">= X", or exact "X.Y.Z"
def version_satisfies(v, cons)
  c = cons.strip
  return true if c == "" || c == "*"
  if c.start_with?("~>")
    floor = c[2..-1].to_s.strip
    return false if vcmp(v, floor) < 0
    parts = floor.split(".")
    return true if parts.length < 2
    ceil = ""
    i = 0
    while i < parts.length - 1
      ceil += "." unless ceil == ""
      ceil += (i == parts.length - 2 ? (parts[i].to_i + 1).to_s : parts[i])
      i += 1
    end
    return vcmp(v, ceil) < 0
  end
  return vcmp(v, c[2..-1].to_s.strip) >= 0 if c.start_with?(">=")
  vcmp(v, c) == 0
end

def satisfies_each(v, cons)
  cons.all? { |c| version_satisfies(v, c) }
end

# MVS pick from packages/<name>.toml: the lowest release satisfying each of
# the constraints. Returns "version\nref" ("" when nothing matches).
def index_select(gdoc, cons)
  n = gdoc.array_len("release")
  sel_v = ""
  sel_r = ""
  i = 0
  while i < n
    t = gdoc.array_table("release", i)
    v = gdoc.get(t, "version")
    r = gdoc.get(t, "ref")
    if v != "" && r != "" && satisfies_each(v, cons)
      if sel_v == "" || vcmp(v, sel_v) < 0
        sel_v = v
        sel_r = r
      end
    end
    i += 1
  end
  sel_v == "" ? "" : sel_v + "\n" + sel_r
end

# the commit the index entry names for a version, "" when it names none
def release_ref(gdoc, ver)
  n = gdoc.array_len("release")
  i = 0
  while i < n
    t = gdoc.array_table("release", i)
    v = gdoc.get(t, "version")
    return gdoc.get(t, "ref") if v != "" && vcmp(v, ver) == 0
    i += 1
  end
  ""
end

# --- carried native C (M2) ----------------------------------------------------
# A package may carry .c/.h sources (R6). spin compiles each .c once into the
# shared cache, keyed by (package, version, toolchain), and hands the objects to
# spinel via --link; the compiler itself never touches package C. Objects are
# project-independent (carried C is not specialized by inference).

def native_cc
  c = ENV["CC"].to_s
  c == "" ? "cc" : c
end

# A filename-safe name for the compiler, for the object cache's directory. CC
# is a command line, not a path: "sccache gcc" and "/usr/lib/ccache/cc" both
# have to reduce to something a directory can be called.
def cc_cache_key
  k = ""
  native_cc.each_char do |ch|
    ok = (ch >= "a" && ch <= "z") || (ch >= "A" && ch <= "Z") ||
         (ch >= "0" && ch <= "9") || ch == "-" || ch == "_" || ch == "."
    k += ok ? ch : "_"
  end
  k
end

# The public runtime headers ship beside the compiler: dev tree ../lib,
# installed tree ./lib. $0 does not resolve symlinks, so when spin runs as
# the /usr/local/bin/spin symlink the sibling is the /usr/local/bin/spinel
# symlink -- probe the install layout (<prefix>/lib/spinel/lib) from there.
# Where the runtime headers are: package C includes "spinel/runtime.h", and
# the compiler ships them beside itself. Resolved from the compiler's own
# path, which is why a PATH-resolved compiler has to be located rather than
# given up on -- `spin install` puts spin in ~/.local/bin with no spinel
# beside it, and returning "" there dropped -I <spinel>/lib from every
# package-C compile. The package then failed on a missing runtime.h while the
# same package built fine from a tree where the two sat together (#4115).
#
# SPINEL_HDR_DIR overrides the search outright, for a layout this cannot guess.
def spinel_hdr_dir
  env = ENV["SPINEL_HDR_DIR"].to_s
  return env if env != "" && File.exist?(File.join(env, "spinel_rt.h"))
  bin = spinel_bin
  if bin == "spinel"
    found = which("spinel")
    # PATH returns the symlink as-is; the lib probe below then walks
    # relative to a symlinked path and misses the install tree.
    found = File.realpath(found) if found != "" && File.symlink?(found)
    bin = found
  end
  return "" if bin == ""
  d = File.expand_path("..", bin)
  a = File.join(d, "lib")
  return a if File.exist?(File.join(a, "spinel_rt.h"))
  up = File.expand_path("..", d)
  b = File.join(up, "lib")
  return b if File.exist?(File.join(b, "spinel_rt.h"))
  c = File.join(up, "lib/spinel/lib")
  return c if File.exist?(File.join(c, "spinel_rt.h"))
  ""
end

# Newline-packed absolute paths kept out of the per-file cc sweep and out of
# the staleness scan that decides whether the cached objects are current.
#
# Two sources. A [[build]] workdir is compiled by the package's own build
# system, so it is not carried C: the sweep must not touch it (no include
# path, and it would hard-fail before [[build]] ever runs -- the toy tinynn
# bounce, #1845). And `[package] exclude` is the author saying a path is not
# part of this build at all. Nothing else can say it: `.rb` enters the build by
# require-reachability, `.c` enters by presence, so an application whose
# repository also holds a C program of its own -- a `main()` beside the Ruby --
# had no way to keep it out (#4105).
#
# The globs are expanded here rather than matched at each candidate, so
# path_excluded? compares a path with each entry and the paths under it, and
# naming a directory prunes its whole subtree (collect_c consults it before it
# recurses, native_sources for each declared file).
def native_excludes(dir)
  mf = File.join(dir, "spin.toml")
  return "" unless File.exist?(mf)
  toml = TomlDoc.parse(File.read(mf))
  out = ""
  i = 0
  while i < toml.array_len("build")
    wd = toml.get(toml.array_table("build", i), "workdir")
    if wd != ""
      out += "\n" unless out == ""
      out += File.expand_path(wd, dir)
    end
    i += 1
  end
  toml.get_array("package", "exclude").split("\n").each do |g|
    next if g == ""
    Dir.glob(File.join(dir, g)).each do |hit|
      out += "\n" unless out == ""
      out += File.expand_path(hit)
    end
  end
  out
end

def path_excluded?(p2, excl)
  full = File.expand_path(p2)
  excl.split("\n").each { |x| return true if x != "" && (full == x || full.start_with?(x + "/")) }
  false
end

# Same exact compare against any newline-packed path list.
def path_in_list?(p2, list)
  list.split("\n").each { |x| return true if x != "" && p2 == x }
  false
end

# A .c that spinel itself emitted is never carried C. It defines main(), and
# through the internal spinel_rt.h it defines a copy of the runtime's
# non-static surface too, so compiling it collides with the generated TU on
# both -- dozens of multiple-definition lines naming symbols, never the file
# that brought them, which is the "very difficult to figure out why" of #4362.
# One `spinel foo.rb -c -o out.c` inside the tree is enough: the compiler's
# own output is otherwise the build's input.
#
# Skipping it is what the author meant, but it is said out loud rather than
# done quietly, because the file may be sitting ON TOP of the source it
# overwrote -- and there the quiet answer would be an undefined symbol instead.
SPINEL_C_BANNER = "/* Generated by Spinel AOT compiler */"
def spinel_emitted_c?(path)
  File.read(path, SPINEL_C_BANNER.length).to_s == SPINEL_C_BANNER
end

# The first line `spinel --emit-rbs` writes (build_rbs_text in src/codegen.c).
SPINEL_RBS_BANNER = "# Generated by spinel --emit-rbs\n"
def spinel_emitted_rbs?(path)
  File.read(path, SPINEL_RBS_BANNER.length).to_s == SPINEL_RBS_BANNER
end

# newline-packed .c paths found by walking the tree (an [] accumulator arg would
# go poly-array and box the paths -- same tuple trap as dep_srcs). This is no
# longer what enters the build: it is the census `native_sources` reports
# against, so a `.c` nobody declared is named rather than silently ignored.
def collect_c(dir, excl)
  out = ""
  Dir.children(dir).each do |e|
    next if e.start_with?(".")
    next if e == "build" || e == "vendor" || e == "test"
    p2 = File.join(dir, e)
    next if path_excluded?(p2, excl)
    if File.directory?(p2)
      out += collect_c(p2, excl)
    elsif e.end_with?(".c")
      out += p2 + "\n"
    end
  end
  out
end

# What a package compiles is what its manifest names:
#
#     [package]
#     sources = ["sp_json.c"]      # or ["*.c"], or ["native/*.c"]
#
# `.c` used to enter the build by PRESENCE while `.rb` entered by
# require-reachability, and that asymmetry is what #4362 was about: a file the
# author never meant as a source -- spinel's own output, or a scratch program an
# agent left beside the sources -- was compiled anyway, and the diagnosis was a
# multiple-definition wall that named symbols rather than the file. Now both
# halves of a package are declared: `.rb` by being required, `.c` by being
# listed. No `sources` key means the package carries no C.
#
# Globs are allowed and expanded here, so `path_excluded?` compares a path with
# each entry and the paths under it, and the undeclared census below is an exact
# compare. `*.c` is deliberately expressible: it is the
# old behaviour, minus spinel's own output, which the banner check still removes
# whether or not a glob matched it -- an allow-list cannot recognise a generated
# file that landed under a name the author declared.
def native_sources(dir, excl)
  mf = File.join(dir, "spin.toml")
  return "" unless File.exist?(mf)
  toml = TomlDoc.parse(File.read(mf))
  out = ""
  toml.get_array("package", "sources").split("\n").each do |g|
    next if g == ""
    hits = 0
    Dir.glob(File.join(dir, g)).each do |p2|
      next if File.directory?(p2)
      next unless p2.end_with?(".c")
      hits += 1
      next if path_excluded?(p2, excl)
      if spinel_emitted_c?(p2)
        $spin_emitted_c += p2 + "\n"
      else
        out += p2 + "\n"
      end
    end
    $spin_empty_source_glob += g + "\n" if hits == 0
  end
  extension_sources = ""
  toml.tables("cext").each do |table|
    toml.get_array(table, "sources").split("\n").each do |pattern|
      Dir.glob(File.expand_path(pattern, dir)).each { |path| extension_sources += path + "\n" }
    end
  end
  # Everything else in the tree is named rather than dropped in silence. The
  # banner check runs here too: an emitted file needs its own message whether or
  # not a glob happened to reach it, because it may be sitting on top of the
  # source it overwrote and "not declared" would be the wrong thing to say.
  collect_c(dir, excl).split("\n").each do |c|
    next if c == ""
    next if path_in_list?(c, out) || path_in_list?(c, extension_sources) || path_in_list?(c, $spin_emitted_c)
    if spinel_emitted_c?(c)
      $spin_emitted_c += c + "\n"
    else
      $spin_undeclared_c += c + "\n"
    end
  end
  out
end

# Headers are reachable by inclusion rather than declared, so the staleness
# scan still walks the tree for `.h`. The `.c` side is the declared list, folded
# in by the caller: a scratch file nobody compiles must not force a rebuild.
def newest_native_input(dir, newest, excl)
  Dir.children(dir).each do |e|
    next if e.start_with?(".")
    next if e == "build" || e == "vendor" || e == "test"
    p2 = File.join(dir, e)
    next if path_excluded?(p2, excl)
    if File.directory?(p2)
      newest = newest_native_input(p2, newest, excl)
    elsif e.end_with?(".h")
      m = File.mtime(p2).to_i
      newest = m if m > newest
    end
  end
  newest
end

# Fingerprint of every header or table file (.h, .inc, .def) a dependent C file
# could include from `dir` (leaving out spin's own build/, vendor/packages/ and
# test/, while keeping a package's own vendor/ headers). Records sorted
# relative path, byte size and mtime so deleting an older header, editing an
# .inc/.def table, or changing a file within the same second moves the stamp.
def native_dep_stamp(dir, prefix, excl)
  entries = []
  Dir.children(dir).sort.each do |e|
    next if e.start_with?(".")
    next if prefix == "" && (e == "build" || e == "test")
    rel = prefix == "" ? e : prefix + "/" + e
    next if rel == "vendor/packages"
    p2 = File.join(dir, e)
    next if path_excluded?(p2, excl)
    if File.directory?(p2)
      sub = native_dep_stamp(p2, rel, excl)
      entries.push(sub) if sub != ""
    elsif e.end_with?(".h") || e.end_with?(".inc") || e.end_with?(".def")
      m = File.mtime(p2)
      entries.push(rel + ":" + File.size(p2).to_s + ":" + m.to_i.to_s + "." + m.nsec.to_s)
    end
  end
  entries.join(",")
end
# Where a package's compiled objects live. Shared across projects and keyed by
# (package, version, commit when fetched from git, toolchain), so the same package is not rebuilt for every
# consumer.
#
# SPIN_NATIVE_CACHE relocates it. Two reasons to want that, both from #4115:
# a build that must not write outside its own tree, and a debugging session
# where the answer differs depending on whether an object is already there --
# pointing it at a scratch directory makes every run start from the same
# state. SPIN_NO_NATIVE_CACHE=1 goes further and rebuilds every time.
def native_cache_dir(key)
  override = ENV["SPIN_NATIVE_CACHE"].to_s
  if override != ""
    d = File.expand_path(override)
    mkdir_p_path(d)
    d = File.join(d, key)
    Dir.mkdir(d) unless Dir.exist?(d)
    return d
  end
  base = ENV["XDG_CACHE_HOME"].to_s
  base = File.join(ENV["HOME"].to_s, ".cache") if base == ""
  base = env_dir(base)
  Dir.mkdir(base) unless Dir.exist?(base)   # a fresh XDG_CACHE_HOME
  d = File.join(base, "spin")
  Dir.mkdir(d) unless Dir.exist?(d)
  d = File.join(d, "native")
  Dir.mkdir(d) unless Dir.exist?(d)
  d = File.join(d, key)
  Dir.mkdir(d) unless Dir.exist?(d)
  d
end

# The directory of one package's objects in that cache.
def native_objs_key(name, dir, version) = name + "-" + version + fetched_rev(dir) + "-" + cc_cache_key

# Compile one package's carried C into the cache; returns the object list
# of PLAIN (.o) entries only. For each .c, a companion "<stem>_mt.o" is
# also built with the same -DSP_THREADS -ftls-model=initial-exec the
# spinel compiler uses for the main binary when the program uses threads
# (lib/sp_process.c and lib/sp_alloc.c read runtime globals through these;
# without the matching thread-local storage class the link fails). Both
# variants land in the same cache directory; spinel's linker (src/main.c)
# computes <stem>_mt.o from each --link and prefers it when the program
# uses threads, falling back to the plain one otherwise. So one build
# serves either kind of project, and the --link list is unchanged.
def native_objs_for(name, dir, version, inc_deps = "")
  excl = native_excludes(dir)
  $spin_emitted_c = ""
  $spin_undeclared_c = ""
  $spin_empty_source_glob = ""
  cs = native_sources(dir, excl)
  $spin_emitted_c.split("\n").each do |g|
    next if g == ""
    rel = g[dir.length + 1..-1].to_s
    $stderr.puts "spin: " + name + "/" + rel + " is spinel's own output and was NOT compiled."
    $stderr.puts "spin:   delete it, or move it out of the package tree. If it overwrote a"
    $stderr.puts "spin:   source of the same name, restore that source: it is gone."
  end
  # A forgotten declaration would otherwise surface as an undefined symbol at
  # link, which is the same "very difficult to figure out why" this change is
  # meant to remove, with the sign flipped. Say it here, where the file is
  # still in hand.
  $spin_undeclared_c.split("\n").each do |g|
    next if g == ""
    rel = g[dir.length + 1..-1].to_s
    $stderr.puts "spin: " + name + "/" + rel + " is not named by [package] sources and was NOT compiled."
  end
  $spin_empty_source_glob.split("\n").each do |g|
    next if g == ""
    $stderr.puts "spin: " + name + ": [package] sources entry \"" + g + "\" matched no .c file."
  end
  return [] if cs == ""
  package_flags = ""
  manifest = File.join(dir,"spin.toml")
  if File.file?(manifest)
    native_doc = TomlDoc.parse(File.read(manifest))
    native_doc.get_array("native","pkg_config").split("\n").each do |library|
      next if library == ""
      spin_die("invalid native pkg-config name: " + library) unless library_name?(library)
      Dir.mktmpdir("spin-native-flags-") do |scratch|
        output = File.join(scratch,"flags")
        found = false
        begin
          pid = Process.spawn("pkg-config","--cflags",library,out:output,err:File::NULL)
          _, status = Process.waitpid2(pid)
          found = status.success?
        rescue SystemCallError
          found = false
        end
        if found
          pkg_config_words(File.read(output)).each { |flag| package_flags += " " + sh_single_quote(flag) }
        else
          $stderr.puts "spin: " + name + ": pkg-config has no " + library + "; compiling without its flags"
        end
      end
    end
  end
  # The cache key names a DIRECTORY, so the compiler part of it has to be
  # spellable as one. A CC of "sccache gcc" or "ccache cc" -- what CI and most
  # developer setups use -- put a space in the path, and the unquoted -o
  # argument below then split into two words at it.
  odir = native_cache_dir(native_objs_key(name, dir, version))
  flags_file = File.join(odir,"pkg-config.flags")
  hdr = spinel_hdr_dir
  hnew = newest_native_input(dir, 0, excl)
  dep_inc_flags = ""
  dep_stamp = ""
  inc_deps.split("\n").each do |dr|
    next if dr == ""
    df = dr.split("\t")
    dd = df[1]
    dep_inc_flags += " -I " + sh_single_quote(dd)
    dep_stamp += "\n" + dd + "=" + native_dep_stamp(dd, "", native_excludes(dd))
  end
  cache_state = package_flags + dep_stamp
  flags_changed = !File.file?(flags_file) || File.read(flags_file) != cache_state
  # a compile that fails below leaves objects of both states
  File.delete(flags_file) if flags_changed && File.file?(flags_file)
  cs.split("\n").each do |c|
    next if c == ""
    m = File.mtime(c).to_i
    hnew = m if m > hnew
  end
  # The runtime headers are part of the object's inputs: a package's C is
  # compiled against spinel_rt.h and the structures the allocators inline
  # (sp_alloc.h's per-worker string slot, sp_gc.h's object heap), and an
  # object built before a layout change writes the old layout into the new
  # runtime -- silently, until a string comes back wrong. The Makefile lists
  # the same four for the bundled packages; the cache keys on them too.
  if hdr != ""
    ["spinel/runtime.h", "spinel_rt.h", "sp_alloc.h", "sp_gc.h", "sp_types.h"].each do |h|
      f = File.join(hdr, h)
      next unless File.exist?(f)
      m = File.mtime(f).to_i
      hnew = m if m > hnew
    end
  end
  objs = []
  cs.split("\n").each do |c|
    rel = c[dir.length + 1..-1].to_s
    # The cache MIRRORS the package tree. Flattening "/" to "_" was not
    # injective: `a/util.c` and `a_util.c` both named `a_util.o`, the second
    # compile overwrote the first, and the link asked for a symbol whose
    # object had been replaced -- with nothing said at any point. A directory
    # cannot collide with a file of the same name, so mirroring settles it,
    # and the path stays one a person can look for.
    base = rel[0..-3]
    [["", ""], ["_mt", " -DSP_THREADS -ftls-model=initial-exec"]].each do |suffix, flags|
      o = File.join(odir, base + suffix + ".o")
      mkdir_p_path(File.dirname(o)) if rel.include?("/")
      if flags_changed || !File.exist?(o) || File.mtime(o).to_i < hnew || ENV["SPIN_NO_NATIVE_CACHE"].to_s != ""
        cmd = native_cc + " -O2" + flags + package_flags + " -c " + sh_single_quote(c) + " -I " + sh_single_quote(dir) + dep_inc_flags
        cmd += " -I " + sh_single_quote(hdr) if hdr != ""
        cmd += " -o " + sh_single_quote(o)
        spin_die("native compile failed: " + rel + " (" + name + ")") unless run_command(cmd)
        # stderr, not stdout: `spin flags` prints a flag string on stdout and
        # a cold cache compiles here first, so progress on stdout would be
        # spliced into the flags the caller passes to the compiler (#4105).
        # In --verbose the run_command echo already shows the full command,
        # so the short status line is redundant there.
        # the suffix names the VARIANT, so it goes after the file name rather
        # than onto it: "nat/nat.c_mt" is not a path anyone can look for
        line = "cc #{name}/#{rel}"
        line += " (threaded)" if suffix != ""
        $stderr.puts line unless $spin_verbose
      end
      # Only the plain .o goes on the --link list; spinel computes the
      # _mt variant from it. Including _mt.o here would have the linker
      # add it twice (once via dedup of the _mt->_mt path, once via
      # the plain->_mt rewrite) and break with multiple-definition errors.
      objs.push(o) if suffix == ""
    end
  end
  File.write(flags_file,cache_state)
  objs
end

# --- declared native build steps ([[build]]) ----------------------------------
#
# A package may vendor an external project with its own build system (cmake,
# make) that carried-C's per-file CC cannot express. `[[build]]` entries in
# its spin.toml declare the step: a command run in a scratch copy of
# `workdir`, optional `patches` applied to that copy first, and `artifacts`
# the run must produce. Entries run at DEPENDENT-APPLICATION BUILD TIME only
# (never at fetch, preserving R2), are consented explicitly, and cache into
# the shared content-keyed native cache. Artifacts reach the link line via
# `[native] libs` entries, where `${build.out}` expands to the package's
# artifact directory -- linking stays on the existing shape-2 surface.

def spin_config_dir
  base = ENV["XDG_CONFIG_HOME"].to_s
  base = File.join(ENV["HOME"].to_s, ".config") if base == ""
  Dir.mkdir(base) unless Dir.exist?(base)
  d = File.join(base, "spin")
  Dir.mkdir(d) unless Dir.exist?(d)
  d
end

def native_trust_file
  File.join(spin_config_dir, "trust")
end

def native_trusted?(name)
  f = native_trust_file
  return false unless File.exist?(f)
  File.read(f).split("\n").include?(name)
end

def native_trust!(name)
  f = native_trust_file
  have = File.exist?(f) ? File.read(f) : ""
  return if have.split("\n").include?(name)
  File.write(f, have + name + "\n")
end

# A package running an external build system is a trust decision the consumer
# makes: the flag/env for this run, a recorded `spin trust <name>`, or -- on
# an interactive terminal -- a per-run prompt. There is deliberately no
# silent default (cargo's build.rs runs unprompted; we don't copy that), and
# a non-interactive build (CI, pipes) never waits on a prompt.
def ensure_native_allowed(name, command)
  return if ENV["SPIN_ALLOW_NATIVE_BUILD"].to_s != ""
  return if native_trusted?(name)
  if $stdin.tty?
    $stderr.puts "spin: package '#{name}' declares a native build step:"
    $stderr.puts "  #{command}"
    $stderr.print "Allow? [y/N/always] "
    ans = $stdin.gets
    ans = ans.nil? ? "" : ans.strip.downcase
    if ans == "always"
      native_trust!(name)
      return
    end
    return if ans == "y" || ans == "yes"
    spin_die("native build not allowed (#{name})")
  end
  $stderr.puts "spin: package '#{name}' declares a native build step:"
  $stderr.puts "  #{command}"
  $stderr.puts "Allow it with --allow-native-build (this run),"
  $stderr.puts "SPIN_ALLOW_NATIVE_BUILD=1 (CI), or `spin trust #{name}` (always)."
  exit 1
end

# Content hasher: the first SHA-256 command of this host that prints the
# hash of "abc" before any name: coreutils' sha256sum, Perl's shasum, then the
# BSDs' own (sha256 -r on OpenBSD and FreeBSD, cksum -a sha256 on OpenBSD and
# NetBSD). cksum is the POSIX floor -- weak, but
# this is a cache key, not a security boundary.
SPIN_SHA256_ABC = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
def native_hasher
  return $spin_hasher if $spin_hasher != ""
  ["sha256sum", "shasum -a 256", "sha256 -r", "cksum -a sha256"].each do |h|
    if sh_read("printf abc | " + h + " 2>/dev/null").split(" ")[0].to_s == SPIN_SHA256_ABC
      $spin_hasher = h
      return h
    end
  end
  $spin_hasher = "cksum"
  "cksum"
end

def native_hash_pipe(shell_producer)
  out = sh_read("(" + shell_producer + ") | " + native_hasher)
  out.split(" ")[0].to_s
end

def native_tree_list(dir, type, gone, lst)
  system("cd " + sh_word(dir) + " && find . -mindepth 1 -name '.*' -prune -o -type " + type + " -print | LC_ALL=C sort > " + sh_word(lst))
  return if gone.empty?
  kept = String.new
  File.read(lst).split("\n").each { |f| kept << f << "\n" unless excluded_file?(gone, f) }
  File.write(lst, kept)
end

# Content hash of a directory tree: the sorted file list plus every file's
# bytes, then each link's name and text. Renames, content changes and links
# pointed elsewhere move the key.
def native_tree_hash(name, dir, excludes = "")
  # dot-entries (.git and friends) are excluded, consistent with collect_c /
  # newest_mtime: a workdir that is a real git clone must not churn the key
  # on fetch metadata, and stale VCS state is not a build input. An entry's
  # own `exclude` globs (build output dirs riding inside a dev workdir) are
  # left out by excluded_paths, as in the build. -mindepth 1: find's first entry is `.` itself, which
  # matches -name '.*' and would prune the WHOLE tree (every workdir hashed
  # as empty input, so source edits never moved the key).
  excludes.split("\n").each do |g|
    spin_die("[[build]] exclude may not contain quotes: #{g}") if g.include?("'")
  end
  gone = excluded_paths(name, dir, excludes, false)
  tmp = ENV["TMPDIR"].to_s
  tmp = shared_tmp if tmp == ""
  # (the list is written and read from inside dir)
  tmp = File.expand_path(tmp)
  # (a dot name, so a $TMPDIR inside dir does not list the list)
  lst = File.join(tmp, ".spin-tree-#{Process.pid}.list")
  native_tree_list(dir, "f", gone, lst)
  h = native_hash_pipe("cat " + sh_word(lst) + " ; cd " + sh_word(dir) + " && while read f; do cat \"$f\"; done < " + sh_word(lst))
  # links are hashed apart, so no file's bytes can pass for one; a tree
  # without links keeps its key
  native_tree_list(dir, "l", gone, lst)
  if File.size(lst) > 0
    h += "+" + native_hash_pipe("cd " + sh_word(dir) + " && while IFS= read -r f; do printf '%s\\0' \"$f\"; readlink \"$f\"; printf '\\0'; done < " + sh_word(lst))
  end
  File.delete(lst)
  h
end

def native_out_dir(name, version, key)
  native_cache_dir(name + "-" + version + "-build-" + key)
end

# Run one package's [[build]] entries (consented, content-cached) and return
# its `[native] libs` for the link line, newline-packed, with ${build.out}
# expanded to the artifact directory. "" when the package declares no build.
# Entries gated on `features` run only when every named feature is in the
# package's own `[features] default` set (consumer-side enablement is a
# later slice); a lib entry whose artifact was feature-skipped is dropped.
def native_build_libs_for(name, dir, version, consumer_feats, output_dirs = nil)
  mf = File.join(dir, "spin.toml")
  return "" unless File.exist?(mf)
  toml = TomlDoc.parse(File.read(mf))
  n = toml.array_len("build")
  return "" if n == 0
  # enabled = the package's own defaults plus what the consuming application
  # switched on for this dependency (cargo-style: features live in the
  # manifest, the source of truth; the lock stays resolution-only)
  enabled = toml.get_array("features", "default")
  consumer_feats.split("\n").each do |cf|
    next if cf == "" || enabled.split("\n").include?(cf)
    enabled += "\n" unless enabled == ""
    enabled += cf
  end

  # one artifact dir per package, keyed over every entry's inputs
  keysrc = "cc=" + File.basename(native_cc) + "\nfeatures=" + enabled
  i = 0
  while i < n
    t = toml.array_table("build", i)
    wd = toml.get(t, "workdir")
    spin_die("[[build]] entry #{i} of #{name}: workdir is required") if wd == ""
    wdir = File.join(dir, wd)
    spin_die("[[build]] entry #{i} of #{name}: no such workdir #{wd}") unless File.directory?(wdir)
    keysrc += "\nworkdir=" + wd + "@" + native_tree_hash(name, wdir, toml.get_array(t, "exclude"))
    keysrc += "\nexclude=" + toml.get_array(t, "exclude")
    keysrc += "\ncommand=" + toml.get(t, "command")
    keysrc += "\nartifacts=" + toml.get_array(t, "artifacts")
    keysrc += "\nfeatures=" + toml.get_array(t, "features")
    toml.get_array(t, "patches").split("\n").each do |pg|
      Dir.glob(File.join(dir, pg)).sort.each do |pf|
        keysrc += "\npatch=" + File.basename(pf) + "@" + native_hash_pipe("cat " + sh_word(pf))
      end
    end
    i += 1
  end
  keyf = File.join(shared_tmp, "spin_key_#{Process.pid}")
  File.write(keyf, keysrc)
  key = native_hash_pipe("cat " + sh_word(keyf))[0..15]
  File.delete(keyf)
  out = native_out_dir(name, version, key)
  output_dirs << out if output_dirs

  i = 0
  while i < n
    t = toml.array_table("build", i)
    gates = toml.get_array(t, "features")
    skip = false
    gates.split("\n").each { |g| skip = true unless enabled.split("\n").include?(g) }
    if skip
      i += 1
      next
    end
    arts = toml.get_array(t, "artifacts")
    spin_die("[[build]] entry #{i} of #{name}: artifacts is required") if arts == ""
    arts.split("\n").each do |a|
      spin_die("[[build]] entry #{i} of #{name}: an artifact may not leave its directory, and may not have \"..\": #{a}") unless stays_inside?(a)
    end
    # Artifacts keep their entry-relative path under ${build.out} (a bare
    # `libggml.a` still lands at the top). Authors namespace colliding names
    # (a CPU and a CUDA libggml.a) by building/declaring them under distinct
    # subpaths -- no per-entry output dir needed (#1845 bounce 3).
    missing = false
    arts.split("\n").each { |a| missing = true unless File.exist?(File.join(out, a)) }
    unless missing
      i += 1
      next   # cached: every artifact already present for this key
    end
    cmdline = toml.get(t, "command")
    spin_die("[[build]] entry #{i} of #{name}: command is required") if cmdline == ""
    # ${build.out} expands in the command too, so a later entry can compile
    # against an earlier entry's artifacts (headers, archives) without
    # snapshotting them into its own tree (#1845 bounce 2). Entries run in
    # declaration order.
    cmdline = cmdline.gsub("${build.out}", out)
    ensure_native_allowed(name, cmdline)
    # scratch copy: the vendored tree stays a read-only input. Dot-entries
    # (.git and friends) are dropped from the copy, consistent with the tree
    # hash -- VCS state is not a build input and a real clone's .git is heavy.
    scratch = out + ".scratch"
    remove_scratch(scratch)
    # -H dereferences the WORKDIR OPERAND itself: a symlinked workdir must
    # copy the pointed-to tree, or the "scratch" is a symlink and every
    # later step (patch, the build command) writes through into the live
    # checkout the link points at. Symlinks inside the tree stay links.
    spin_die("native build: cannot copy #{name}'s workdir") unless system("cp -RH " + sh_word(File.join(dir, toml.get(t, "workdir"))) + " " + sh_word(scratch))
    spin_die("native build: #{name}'s workdir copied as a symlink, not a tree") unless File.directory?(scratch) && !File.symlink?(scratch)
    dirs_writable(scratch)
    system("find " + sh_word(scratch) + " -mindepth 1 -name '.*' -prune -exec rm -rf {} + 2>/dev/null")
    # (a link is removed, never what it points to)
    remove_excluded(name, scratch, excluded_paths(name, scratch, toml.get_array(t, "exclude"), true).keys)
    toml.get_array(t, "patches").split("\n").each do |pg|
      Dir.glob(File.join(dir, pg)).sort.each do |pf|
        unless system("patch -s -p1 -d " + sh_word(scratch) + " < " + sh_word(pf))
          remove_scratch(scratch)
          spin_die("native build: patch failed: #{File.basename(pf)} (#{name})")
        end
      end
    end
    # Progress, so on stderr like the cc lines, and the build tool's own output with it:
    # `spin flags` prints the compiler flags on stdout, and a cold cache runs this step
    # first, which spliced the command line (and anything the tool printed) into them.
    $stderr.puts "native #{name}: #{cmdline}"
    unless system("cd " + sh_word(scratch) + " && ( #{cmdline} ) 1>&2")
      remove_scratch(scratch)
      spin_die("native build failed (#{name})")
    end
    arts.split("\n").each do |a|
      built = File.join(scratch, a)
      unless File.exist?(built)
        remove_scratch(scratch)
        spin_die("native build of #{name} did not produce declared artifact: #{a}")
      end
      # a link may not lead the copy to a file outside the workdir
      unless File.realpath(built).start_with?(File.realpath(scratch) + "/")
        remove_scratch(scratch)
        spin_die("native build of #{name}: an artifact may not leave its directory through a link: #{a}")
      end
      dest = File.join(out, a)
      ddir = File.dirname(dest)
      system("mkdir -p " + sh_word(ddir)) unless Dir.exist?(ddir)
      system("cp " + sh_word(built) + " " + sh_word(dest))
    end
    remove_scratch(scratch)
    i += 1
  end

  # Artifact names declared by feature-DISABLED entries: a [native] libs
  # reference to one of these silently drops out (the feature is off); a
  # missing path declared by NO entry at all is an authoring error and dies
  # loud (a stale path otherwise surfaces as hundreds of undefined symbols
  # at link time, #2010).
  gated_off = ""
  i = 0
  while i < n
    t = toml.array_table("build", i)
    gates = toml.get_array(t, "features")
    skip = false
    gates.split("\n").each { |g| skip = true unless enabled.split("\n").include?(g) }
    if skip
      toml.get_array(t, "artifacts").split("\n").each do |a|
        gated_off += "\n" unless gated_off == ""
        gated_off += a
      end
    end
    i += 1
  end
  libs = ""
  toml.get_array("native", "libs").split("\n").each do |l|
    path = l.gsub("${build.out}", out)
    unless File.exist?(path)
      rel = l.gsub("${build.out}/", "").gsub("${build.out}", "")
      next if gated_off.split("\n").include?(rel)   # feature-skipped: drops out
      spin_die("[native] libs of #{name}: #{l} was not produced by any [[build]] entry")
    end
    libs += "\n" unless libs == ""
    libs += path
  end
  libs
end

# --- shared cache & git sources (M1) -----------------------------------------

def cache_packages_dir
  base = ENV["XDG_CACHE_HOME"].to_s
  base = File.join(ENV["HOME"].to_s, ".cache") if base == ""
  base = env_dir(base)
  Dir.mkdir(base) unless Dir.exist?(base)   # a fresh XDG_CACHE_HOME
  d = File.join(base, "spin")
  Dir.mkdir(d) unless Dir.exist?(d)
  g = File.join(d, "packages")
  Dir.mkdir(g) unless Dir.exist?(g)
  g
end

def sh_read(cmd)
  tmp = File.join(shared_tmp, "spin_out_#{Process.pid}")
  system(cmd + " > " + sh_word(tmp) + " 2>/dev/null")
  out = File.exist?(tmp) ? File.read(tmp).strip : ""
  File.delete(tmp) if File.exist?(tmp)
  out
end

def gem_version_of(dir)
  mf = File.join(dir, "spin.toml")
  return "0.0.0" unless File.exist?(mf)
  v = TomlDoc.parse(File.read(mf)).get("package", "version")
  v == "" ? "0.0.0" : v
end

# "-<short sha>" for a package fetched from git, "" for any other directory. One version
# can name many commits, so what is cached for a package is named by both.
def fetched_rev(dir)
  stamp = File.join(dir, ".spin-sha")
  return "" unless File.exist?(stamp)
  sha = File.read(stamp).strip[0, 12].to_s
  # (a path dependency ships what it likes under this name)
  path_part?(sha) ? "-" + sha : ""
end

# The text of `path`, which is removed; "" when there is none.
def take_file(path)
  return "" unless File.exist?(path)
  text = File.read(path)
  File.delete(path)
  text
end

# Fetch (or reuse) a git source; returns "dir\nversion\nsha", or
# "!message\x01git's own text" when the source cannot be had: the caller
# decides whether that ends the run, so nothing of a failure is printed here.
# spin names a copy <name>-<version> in vendor/packages, with the commit after
# it in the cache. A search for "aa-*" finds other packages' copies too, so a
# found folder has to have that name.
def cache_copy?(dir, name, sha)
  File.basename(dir) == name + "-" + gem_version_of(dir) + "-" + sha[0, 12].to_s
end

# the package name the spin.toml in `dir` gives, "" when it gives none
def manifest_name(dir)
  mf = File.join(dir, "spin.toml")
  File.exist?(mf) ? TomlDoc.parse(File.read(mf)).get("package", "name") : ""
end

# The vendored copies of `name` under `root` that spin named for it
def exact_copies(root, name)
  Dir.glob(File.join(root, "vendor/packages") + "/" + name + "-*").select do |h|
    File.directory?(h) && File.basename(h) == name + "-" + gem_version_of(h)
  end
end

# Folders under vendor/packages matching <name>-* whose spin.toml sets package
# name to `name`, or whose manifest name is empty and .spin-sha is absent
def extra_copies(root, name)
  Dir.glob(File.join(root, "vendor/packages") + "/" + name + "-*").select do |h|
    next false unless File.directory?(h)
    said = manifest_name(h)
    said == name || (said == "" && !File.exist?(File.join(h, ".spin-sha")))
  end
end

# ... and those that say they are `name`: the folders spin named whose
# spin.toml agrees or names none, else the folders that name this package and
# those made by hand (no stamp and no name)
def named_copies(root, name)
  agreed = exact_copies(root, name).select { |h| said = manifest_name(h); said == "" || said == name }
  return agreed unless agreed.empty?
  extra_copies(root, name)
end

# A folder spin named for a package that calls itself otherwise is the last choice
def vendored_copies(root, name)
  named = named_copies(root, name)
  named.empty? ? exact_copies(root, name) : named
end

# The one copy an emptied path folder is built from, "" when there is none
def emptied_copy(root, name)
  copies = vendored_copies(root, name)
  copies.length == 1 ? copies[0] : ""
end

def git_fetch(name, url, ref, want_sha)
  url = git_url(url)
  ref = ref.strip
  # url, ref and want_sha come from a manifest, the index or spin.lock: each
  # is one quoted word to the shell, and none is an option to git
  if url.start_with?("-") || ref.start_with?("-") || want_sha.start_with?("-")
    return "!fetch failed: " + name + ": a git URL, ref or commit cannot begin with \"-\""
  end
  pkgs = cache_packages_dir
  # a previously locked SHA that is already cached wins (offline path)
  if want_sha != ""
    hits = Dir.glob(pkgs + "/" + name + "-*")
    hits.each do |h|
      stamp = File.join(h, ".spin-sha")
      next unless File.exist?(stamp)
      if File.read(stamp).strip == want_sha && cache_copy?(h, name, want_sha)
        return h + "\n" + gem_version_of(h) + "\n" + want_sha
      end
    end
  end
  # Staging is PER PROCESS. A path fixed per package name is shared by every
  # concurrent caller in one tree: each `rm -rf`s what another is cloning into,
  # and the second clone finds a non-empty directory and dies. Eight parallel
  # `spin flags` left seven failures and seven empty flag strings, which
  # `$(shell ...)` in a Makefile turns into a silent build with no -I at all
  # (#4393).
  tmp = File.join(pkgs, ".fetch-" + name + "-" + Process.pid.to_s)
  qtmp = sh_word(tmp)
  system("rm -rf " + qtmp)
  cloned = false
  if want_sha != ""
    # materialize the exact pinned/selected commit: fetch it directly
    # (works on file:// and GitHub); a server refusing SHA fetches falls
    # back to the full clone + checkout below. The fetch needs a repository in
    # the commit's object format; a git before 2.29 has no --object-format.
    fmt = want_sha.length == 64 ? "sha256" : "sha1"
    cloned = system("mkdir -p " + qtmp) &&
             (system("git -C " + qtmp + " init -q --object-format=" + fmt + " 2>/dev/null") ||
              system("git -C " + qtmp + " init -q 2>/dev/null")) &&
             system("git -C " + qtmp + " fetch -q --depth 1 -- " + sh_word(url) + " " + sh_word(want_sha) + " 2>/dev/null") &&
             system("git -C " + qtmp + " checkout -q FETCH_HEAD 2>/dev/null")
    system("rm -rf " + qtmp) unless cloned
  end
  unless cloned
    said = tmp + ".err"   # git's stderr, held until the outcome is known
    File.delete(said) if File.exist?(said)
    refarg = ref == "" ? "" : " --branch " + sh_word(ref)
    depth = want_sha == "" ? " --depth 1" : ""
    ok = system("git clone -q" + depth + refarg + " -- " + sh_word(url) + " " + qtmp + " 2>" + sh_word(said))
    unless ok
      system("rm -rf " + qtmp)
      return "!fetch failed: git clone " + url + "\x01" + take_file(said)
    end
    if want_sha != ""
      okc = system("git -C " + qtmp + " checkout -q " + sh_word(want_sha) + " 2>>" + sh_word(said))
      unless okc
        system("rm -rf " + qtmp)
        return "!fetch failed: " + name + " has no commit " + want_sha + "\x01" + take_file(said)
      end
    end
    $stderr.print take_file(said)   # what git warns of in a fetch that worked
  end
  sha = sh_read("git -C " + qtmp + " rev-parse HEAD")
  return "!fetch failed: no HEAD sha for " + url if sha == ""
  return "!fetch verify failed: wanted " + want_sha + ", got " + sha if want_sha != "" && sha != want_sha
  ver = gem_version_of(tmp)
  unless version_part?(ver)
    system("rm -rf " + qtmp)
    return "!" + name + ": not a version: " + ver
  end
  final = File.join(pkgs, name + "-" + ver + "-" + sha[0, 12].to_s)
  stamp = File.join(final, ".spin-sha")
  # Someone else may have published this exact commit while we fetched. Take
  # theirs rather than removing it: a concurrent caller's `-I` already points
  # inside that directory, and `rm -rf` on it pulled the include path out from
  # under a build that was using it.
  if File.directory?(final) && File.exist?(stamp) && File.read(stamp).strip == sha
    system("rm -rf " + qtmp)
    return final + "\n" + ver + "\n" + sha
  end
  system("rm -rf " + sh_word(File.join(tmp, ".git")))
  File.write(File.join(tmp, ".spin-sha"), sha + "\n")
  # rename(2) is atomic and REFUSES to nest into an existing directory, which
  # is what makes losing the race detectable rather than silent -- `mv` would
  # have moved our tree INSIDE theirs.
  ok2 = false
  begin
    File.rename(tmp, final)
    ok2 = true
  rescue StandardError
    if File.exist?(stamp) && File.read(stamp).strip == sha
      system("rm -rf " + qtmp)          # they published what we wanted
      ok2 = true
    else
      system("rm -rf " + sh_word(final))        # a stale tree at another sha
      ok2 = system("mv " + qtmp + " " + sh_word(final))
    end
  end
  return "!fetch failed: cannot place " + final unless ok2
  final + "\n" + ver + "\n" + sha
end

# --- spin.lock ----------------------------------------------------------------

def write_lock(root, lines)
  body = "# generated by spin lock -- diff me, don't edit me\n"
  lines.each { |l| body += l }
  File.write(File.join(root, "spin.lock"), body)
end

# Resolve all [dependencies] of the manifest at `root` (recursively through
# fetched gems), preferring SHAs recorded in spin.lock. Returns newline-packed
# records "name\tdir\tversion\tgit\tsha_or_path" joined by \n.
def resolve_deps(root, offline, writes)
  DepResolver.new(root, offline, writes).resolve
end

# Resolution runs in rounds. A round walks the graph from the root and reads
# each dependency's source and version from what the round before collected,
# so the order of the manifests has no say. The first round that collects
# what it started from is the answer, and it holds the constraints of the
# chosen versions alone.
#
# A mention is "kind\x01source\x01spec\x01ref\x01from\x01root": kind is path,
# git or index; spec is the path or URL as written, or the constraint.
class DepResolver
  def initialize(root, offline, writes)
    @writes = writes   # this command writes spin.lock
    @root = root
    @offline = offline
    lf = File.join(root, "spin.lock")
    @lock = TomlDoc.parse("")
    @lock = TomlDoc.parse(File.read(lf)) if File.exist?(lf)
    @fetched = { "" => "" }
    @index = ""   # index_dir, once: it asks git for the clone's origin
    # read once, however many rounds ask: each manifest and index entry, each
    # offline copy, and the compiler's revision (a process per question)
    @manifests = { "" => TomlDoc.new }
    @entries = { "" => TomlDoc.new }
    @versions = { "" => "" }
    @copies = { "" => "" }
    @refs = { "" => "" }
    @rev = ""
    @rev_read = false
    @known = { "" => "" }   # dep => mentions of the round before
    @found = { "" => "" }   # dep => mentions of this round
    @warnings = ""
    @errors = { "" => "" }   # dep => why it has no record
    @notes = { "" => "" }    # dep => what to print ahead of that error
  end

  def resolve
    past = { "" => "" }
    while true
      out = walk
      now = signature(@found)
      break if now == signature(@known)
      die_unsettled(now) if past.key?(now)
      past[now] = "1"
      @known = @found
    end
    failed = @errors.keys.sort
    if failed.length > 1
      dep = failed[1]   # ("" sorts first)
      $stderr.print @notes[dep] if @notes.key?(dep)
      spin_die(@errors[dep])
    end
    @warnings.split("\n").each { |w| $stderr.puts w }
    out
  end

  def signature(mentions)
    lines = ""
    mentions.keys.each do |dep|
      next if dep == ""
      mentions[dep].split("\n").each { |m| lines += dep + "\x01" + m + "\n" }
    end
    lines.split("\n").sort.join("\n")
  end

  # The rounds have come back to `first`: once more around the cycle, to name
  # each package whose mentions change in it.
  def die_unsettled(first)
    names = ""
    while true
      @known = @found
      walk
      (@known.keys + @found.keys).uniq.each do |dep|
        a = @known.key?(dep) ? @known[dep] : ""
        b = @found.key?(dep) ? @found[dep] : ""
        names += dep + "\n" if a.split("\n").sort != b.split("\n").sort
      end
      break if signature(@found) == first
    end
    spin_die("dependency resolution does not settle: the choice of " + names.split("\n").uniq.sort.join(", ") + " keeps changing (name a version in spin.toml)")
  end

  def walk
    @found = { "" => "" }
    @warnings = ""
    @errors = { "" => "" }
    @notes = { "" => "" }
    out = ""
    seen = { "" => "" }
    queue = [@root]
    labels = { @root => "this project" }
    while queue.length > 0
      cur = queue.shift.to_s
      toml = manifest_at(cur)
      toml.table_keys("dependencies").each do |dep|
        note(dep, toml, cur, labels[cur])
        next if seen.key?(dep)
        seen[dep] = "1"
        next unless @known.key?(dep)
        rec = choose(dep)
        next if rec == ""
        ver = rec.split("\t")[2].to_s
        unless version_part?(ver)
          fail_dep(dep, dep + ": not a version: " + ver)
          next
        end
        out += rec + "\n"
        f = rec.split("\t")
        labels[f[1]] = dep + " " + f[2]
        queue.push(f[1])
      end
    end
    out
  end

  # the manifest in `dir`, empty when there is none
  def manifest_at(dir)
    unless @manifests.key?(dir)
      mf = File.join(dir, "spin.toml")
      @manifests[dir] = TomlDoc.parse(File.exist?(mf) ? File.read(mf) : "")
    end
    @manifests[dir]
  end

  def version_at(dir)
    @versions[dir] = gem_version_of(dir) unless @versions.key?(dir)
    @versions[dir]
  end

  def note(dep, toml, cur, from)
    pth = toml.get_inline("dependencies", dep, "path")
    url = toml.get_inline("dependencies", dep, "git")
    ref = ""
    if pth != ""
      kind = "path"
      src = File.expand_path(pth, cur)
      spec = pth
    elsif url != ""
      kind = "git"
      ref = toml.get_inline("dependencies", dep, "ref")
      src = git_source(url) + " " + ref.strip
      spec = url
    else
      # a plain string value is an index constraint: foo = "~> 1.2" / "*";
      # with per-dep features it moves inline: foo = { version = "*", features = [..] }
      kind = "index"
      src = ""
      spec = toml.get("dependencies", dep)
      spec = toml.get_inline("dependencies", dep, "version") if spec == ""
    end
    m = kind + "\x01" + src + "\x01" + spec + "\x01" + ref + "\x01" + from + "\x01" + (cur == @root ? "root" : "dep")
    @found[dep] = @found.key?(dep) ? @found[dep] + "\n" + m : m
  end

  def fail_dep(dep, message)
    @errors[dep] = message
    ""
  end

  # a fetch that failed: "!message\x01git's own text" (git_fetch)
  def fail_fetch(dep, rec, note)
    parts = rec[1..-1].to_s.split("\x01")
    git = parts.length > 1 ? parts[1] : ""
    text = (note == "" ? "" : note + "\n") + git
    @notes[dep] = text if text != ""
    fail_dep(dep, parts[0])
  end

  # The record of `dep` from the mentions of the round before, "" when there
  # is none to give. The project's own spin.toml names the source; without it
  # the packages have to agree.
  def choose(dep)
    return fail_dep(dep, "not a package name: " + dep) unless path_part?(dep)
    met = @known[dep].split("\n")   # in walk order
    mentions = met.sort
    win = ""
    mentions.each do |m|
      win = m if m.split("\x01", -1)[5] == "root"
    end
    if win == ""
      win = mentions[0]
      w = win.split("\x01", -1)
      mentions.each do |m|
        f = m.split("\x01", -1)
        next if f[0] == w[0] && f[1] == w[1]
        return fail_dep(dep, "dependency " + dep + " has two sources: " + describe(w) + " and " + describe(f) + " (name one in this project's spin.toml)")
      end
      win = spelling(dep, met) if w[0] != "index"
    end
    w = win.split("\x01", -1)
    return choose_path(dep, w[1], w[2]) if w[0] == "path"
    return choose_git(dep, w[2], w[3]) if w[0] == "git"
    cons = ""
    named = ""
    mentions.each do |m|
      f = m.split("\x01", -1)
      next unless f[0] == "index"
      c = f[2] == "" ? "*" : f[2]
      cons += c + "\n"
      named += c + " (from " + f[4] + ")\n"
    end
    choose_index(dep, cons.split("\n").uniq, named.split("\n").uniq.join(", "))
  end

  # One source may be written several ways: the way spin.lock has, so that a
  # lock holds whatever the order of the packages, else the first one met.
  def spelling(dep, met)
    url = @lock.get("lock." + dep, "git")
    ref = @lock.get("lock." + dep, "requested")
    met.each do |m|
      f = m.split("\x01", -1)
      return m if f[0] == "git" && f[2] == url && f[3] == ref
    end
    met[0]
  end

  def describe(f)
    what = "the index"
    what = "path " + f[2] if f[0] == "path"
    what = "git " + f[2] + (f[3] == "" ? "" : " ref " + f[3]) if f[0] == "git"
    what + " (from " + f[4] + ")"
  end

  def choose_path(dep, dir, written)
    return fail_dep(dep, "dependency " + dep + ": path not found: " + written) unless File.directory?(dir)
    ver = version_at(dir)
    # an emptied folder (a submodule not checked out) has its version, and is
    # built, from its copy in vendor/packages when there is just the one
    if Dir.children(dir).empty?
      copy = emptied_copy(@root, dep)
      if copy != ""
        ver = version_at(copy)
        said = manifest_name(copy)
        # (an unversioned one is read as before: the key need not be the name)
        if said != "" && said != dep && ver != "0.0.0"
          return fail_dep(dep, "dependency " + dep + ": " + written + " is empty and vendor/packages/" + File.basename(copy) + " is a copy of " + said)
        end
      end
    end
    dep + "\t" + dir + "\t" + ver + "\tpath\t" + written
  end

  # the cached or vendored copy of the commit, "" when there is none
  def offline_copy(dep, sha)
    k = dep + "\x01" + sha
    @copies[k] = find_copy(dep, sha) unless @copies.key?(k)
    hit = @copies[k]
    if hit != "" && sha != "" && !File.exist?(File.join(hit, ".spin-sha"))
      @warnings += "spin: warning: vendor/packages/" + File.basename(hit) + " has no .spin-sha; using it unchecked\n"
    end
    hit
  end

  def find_copy(dep, sha)
    hit = ""
    Dir.glob(cache_packages_dir + "/" + dep + "-*").each do |h|
      st = File.join(h, ".spin-sha")
      hit = h if sha != "" && File.exist?(st) && File.read(st).strip == sha && cache_copy?(h, dep, sha)
    end
    if hit == ""
      vendored_copies(@root, dep).each do |h|
        st = File.join(h, ".spin-sha")
        next if !File.exist?(st) && hit != "" && File.exist?(File.join(hit, ".spin-sha"))
        hit = h if sha == "" || !File.exist?(st) || File.read(st).strip == sha
      end
    end
    if hit == "" && sha != ""
      extra_copies(@root, dep).each do |h|
        st = File.join(h, ".spin-sha")
        if File.exist?(st) && File.read(st).strip == sha
          hit = h
          break
        end
      end
    end
    hit
  end

  # git_fetch, once for one source and commit across the rounds
  def fetch_once(dep, url, ref, sha)
    k = dep + "\x01" + url + "\x01" + ref + "\x01" + sha
    @fetched[k] = git_fetch(dep, url, ref, sha) unless @fetched.key?(k)
    @fetched[k]
  end

  def choose_git(dep, url, ref)
    want = @lock.get("lock." + dep, "ref")
    # The pin is the commit the manifest asked for when it was locked. A
    # manifest whose git URL or ref has changed since asks for another,
    # so the pin is dropped and the dependency resolved again, as an index
    # pin outside its constraint is reselected below: bumping `ref` from
    # one tag to the next used to keep the old tag's commit until
    # spin.lock was deleted. A lock written before `requested` was
    # recorded keeps its pin unless the URL changed.
    state = want == "" ? "" : pin_state(dep, url, ref, want)
    moved = state == "moved"
    if moved
      @warnings += "spin: spin.lock pins " + dep + " for another git source or ref; resolving it again\n"
      want = ""
    end
    rec = ""
    if @offline
      # Offline nothing can say which commit the new ref names, and the
      # vendored copy is the old pin's: resolving it there would lock
      # that copy under the new ref. So a moved pin is refused offline.
      return fail_dep(dep, "--offline: " + dep + "'s git source or ref changed since spin.lock; resolve it online first (spin lock)") if moved
      hit = offline_copy(dep, want)
      return fail_dep(dep, "--offline: " + dep + " not in cache or vendor (spin fetch/vendor first)") if hit == ""
      # with no pin, the copy's own stamp names the commit
      st = File.join(hit, ".spin-sha")
      want = File.read(st).strip if want == "" && File.exist?(st)
      rec = hit + "\n" + version_at(hit) + "\n" + want.to_s
    else
      rec = fetch_once(dep, url, ref, want)
      return fail_fetch(dep, rec, "") if rec.start_with?("!")
    end
    parts = rec.split("\n")
    # want may be "" (no spin.lock yet): split drops the trailing empty
    # field, so read the SHA defensively rather than trusting parts[2].
    sha = parts.length > 2 ? parts[2] : ""
    out = dep + "\t" + parts[0] + "\t" + parts[1] + "\tgit\t" + url + "\x01" + sha + "\x01" + ref
    state == "unchecked" ? out + "\x01?" : out
  end

  # What spin.lock's pin of commit `want` is to a git source: "" it holds,
  # "moved" it is another source's or ref's, "unchecked" it is held and nobody
  # could say whether the ref names it.
  #
  # A record with no `requested` is an index pin, or a git pin older than the
  # key. Its URL is compared as written. A tag has to name the pinned commit; a
  # branch may have advanced, so it keeps the pin.
  def pin_state(dep, url, ref, want)
    lt = "lock." + dep
    if @lock.table_keys(lt).include?("requested")
      same = git_source(@lock.get(lt, "git")) == git_source(url) && @lock.get(lt, "requested").strip == ref.strip
      return same ? "" : "moved"
    end
    return "moved" if @lock.get(lt, "git") != url
    return "" if ref.strip == ""
    r = ref.strip
    return "" if hex?(r) && want.start_with?(r)
    # only a command that writes spin.lock asks the repository; the others
    # take the pin as it is, as before
    return "unchecked" if @offline || !@writes || (hex?(r) && (r.length == 40 || r.length == 64))
    k = url + "\x01" + ref.strip
    @refs[k] = ref_commit(url, ref.strip) unless @refs.key?(k)
    named = @refs[k]
    return "unchecked" if named == ""
    return "" if named == "branch" || named == want
    # no branch and no tag of that name: a name that is gone, or a commit,
    # which a clone cannot be asked for, so another one is left unrecorded
    return want.start_with?(ref.strip) || !hex?(ref.strip) ? "" : "unchecked" if named == "none"
    "moved"
  end

  def hex?(s)
    s.length >= 4 && s.each_char.all? { |c| "0123456789abcdef".include?(c) }
  end

  # What `ref` is in the repository at `url`, as git clone --branch takes it:
  # "branch", the commit a tag names, "none" when there is neither, "" when
  # the repository cannot be asked
  def ref_commit(url, ref)
    names = ["HEAD", "refs/heads/" + ref, "refs/tags/" + ref + "^{}", "refs/tags/" + ref]
    said = sh_read("GIT_TERMINAL_PROMPT=0 git ls-remote -- " + sh_word(git_url(url)) + names.map { |n| " " + sh_word(n) }.join)
    return "" if said == ""
    found = { "" => "" }
    said.split("\n").each do |line|
      f = line.split("\t")
      found[f[1]] = f[0] if f.length > 1
    end
    return "branch" if found.key?(names[1])
    return found[names[2]] if found.key?(names[2])
    found.key?(names[3]) ? found[names[3]] : "none"
  end

  def choose_index(dep, cons, named)
    @index = index_dir(@offline) if @index == ""
    unless @entries.key?(dep)
      gf = File.join(@index, "packages", dep + ".toml")
      return fail_dep(dep, "not in the index: " + dep + " (spin add " + dep + " --git URL is the escape hatch)") unless File.exist?(gf)
      @entries[dep] = TomlDoc.parse(File.read(gf))
    end
    gdoc = @entries[dep]
    repo = gdoc.get("", "repo")
    return fail_dep(dep, "index entry for " + dep + " lacks a repo") if repo == ""
    # verify-not-select: a lock ref that still satisfies the constraints
    # pins the build; one that no longer does is reselected (spin lock
    # rewrites the pin).
    want = @lock.get("lock." + dep, "ref")
    lv = @lock.get("lock." + dep, "version")
    # A pin locked from another address holds when the index names that commit
    # for the locked version (a moved or renamed repository, a mirror). One it
    # does not name, as a former git source's, is dropped; offline it is
    # what there is, and spin.lock keeps its address for an online run to see.
    lg = @lock.get("lock." + dep, "git")
    former = ""   # the commit of `lg` that the index does not name
    if want != "" && lg != "" && git_source(lg) != git_source(repo)
      named_ref = release_ref(gdoc, lv)
      former = want if named_ref != want
      if former != "" && !@offline
        @warnings += "spin: spin.lock pins " + dep + " for another git source or ref; resolving it again\n"
        want = ""
      end
    end
    if want != "" && satisfies_each(lv, cons)
      sel_v = lv
      sel_r = want
    else
      sel = index_select(gdoc, cons)
      return fail_dep(dep, "no release of " + dep + " satisfies " + named) if sel == ""
      parts = sel.split("\n")
      sel_v = parts[0]
      sel_r = parts[1]
      @warnings += "spin: spin.lock pins " + dep + " " + lv + " outside " + cons.sort.join(", ") + "; reselecting " + sel_v + "\n" if want != ""
    end
    note = probe_note(dep, sel_v, gdoc)
    rec = ""
    if @offline
      hit = offline_copy(dep, sel_r)
      return fail_dep(dep, "--offline: " + dep + " not in cache or vendor (spin fetch/vendor first)") if hit == ""
      rec = hit + "\n" + version_at(hit) + "\n" + sel_r
    else
      rec = fetch_once(dep, repo, "", sel_r)
      return fail_fetch(dep, rec, note) if rec.start_with?("!")
    end
    @warnings += note + "\n" if note != ""
    parts = rec.split("\n")
    sha = parts.length > 2 ? parts[2] : sel_r
    from = former != "" && sha == former ? lg : repo
    dep + "\t" + parts[0] + "\t" + sel_v + "\tindex\t" + from + "\x01" + sha
  end

  # R8: surface recorded probe results for the selected release. A fail
  # recorded against THIS compiler build is a strong warning; the newest
  # fail against any build still warns. Never an error -- the build tells.
  # "" when there is nothing to warn about.
  def probe_note(dep, ver, gdoc)
    return "" if gdoc.array_len("probe") == 0
    unless @rev_read
      @rev = spinel_rev
      @rev_read = true
    end
    myrev = @rev
    exact = ""
    latest = ""
    latest_detail = ""
    pi = 0
    while pi < gdoc.array_len("probe")
      t2 = gdoc.array_table("probe", pi)
      if gdoc.get(t2, "version") == ver
        r2 = gdoc.get(t2, "result")
        latest = r2
        latest_detail = gdoc.get(t2, "detail")
        exact = r2 if myrev != "" && gdoc.get(t2, "spinel") == myrev
      end
      pi += 1
    end
    if exact == "fail"
      return "spin: warning: " + dep + " " + ver + " is recorded FAILING with this compiler build" + (latest_detail == "" ? "" : " (" + latest_detail + ")")
    elsif exact == "" && latest == "fail"
      return "spin: warning: " + dep + " " + ver + "'s newest probe is a fail" + (latest_detail == "" ? "" : " (" + latest_detail + ")")
    end
    ""
  end
end

# --- manifest ----------------------------------------------------------------

# The keys spin and its tools (tools/cext-build.rb, tools/gen_package_facts.rb)
# read in a spin.toml table, newline-packed: "*" for [dependencies], whose
# keys are package names, and "" for a table read for none
def manifest_keys_read(toml, table)
  ab = toml.array_base(table)
  return "workdir\ncommand\nartifacts\nfeatures\nexclude\npatches" if ab == "build"
  return "" if ab != ""
  return "*" if table == "dependencies"
  return "name\nversion\nsources\nexclude\nallocator\nboot\nrides" if table == "package"
  return "default" if table == "features"
  return "libs\npkg_config" if table == "native"
  return "module\nentries" if table == "ext"
  return "init\nsources\ncflags\nlibs\ninit_imports\nrequire" if table.start_with?("cext.")
  ""
end

# A line on stderr for each key of the manifest that is read in none of
# these tables, such as `[build] spinel-flags`
def warn_unread_manifest_keys(toml)
  toml.table_names.each do |table|
    known = manifest_keys_read(toml, table)
    next if known == "*"
    names = known.split("\n")
    ab = toml.array_base(table)
    shown = ab != "" ? "[[#{ab}]] " : (table == "" ? "" : "[#{table}] ")
    toml.table_keys(table).each do |key|
      $stderr.puts "spin: spin.toml: #{shown}#{key} is ignored (spin reads no such setting)" unless names.include?(key)
    end
  end
end

# A gem can have a setup.rb beside lib/ and an extension under ext/.
def dependency_roots(dir)
  lib = File.join(dir, "lib")
  return [dir] if File.file?(File.join(dir, "spin.toml")) || !File.directory?(lib)
  [lib, dir]
end

class Project
  attr_reader :root, :name, :dep_paths, :allocator

  def initialize(root, writes = false)
    @root = root
    toml = TomlDoc.parse(File.read(File.join(root, "spin.toml")))
    warn_unread_manifest_keys(toml)
    nm = toml.get("package", "name")
    if nm == ""
      base = File.basename(root)
      base = base[7..-1] if base.start_with?("spinel-")
      nm = base
    end
    @name = nm
    # `[package] allocator`. A malloc replacement is a property of the
    # PROGRAM, not of the compiler: a server allocates for its whole life
    # where a batch job barely allocates at all, and only the manifest knows
    # which this is. "" (the default) and "system" both mean the platform's
    # own allocator. Read from THIS manifest only: a dependent never compiles
    # a dependency's bin/, so a dependency's choice cannot reach the program
    # being built -- and a process has one allocator, which is not a decision
    # a library makes for its dependents.
    @allocator = toml.get("package", "allocator")
    # It reaches the link line as -l<name> and the pkg-config lookup as an
    # argument, both through the shell, so it has to be a library name.
    if @allocator != "" && @allocator != "system" && !library_name?(@allocator)
      $stderr.puts "spin: [package] allocator \"#{@allocator}\" is not a library name (letters, digits and _ . + -)"
      exit 1
    end
    # per-dependency feature enablement from THIS manifest's [dependencies]
    # inline specs (dep = { ..., features = ["cuda"] }); root-level only --
    # transitive feature unification is out of scope
    @dep_features = { "" => "" }
    toml.table_keys("dependencies").each do |dep|
      f = toml.inline_array("dependencies", dep, "features")
      @dep_features[dep] = f if f != ""
    end
    @dep_paths = []
    restore_vendored(root)
    @dep_records = resolve_deps(root, ENV["SPIN_OFFLINE"].to_s.length > 0, writes)
    # tab-packed name\tdir\tversion records (an array of tuples would go
    # poly and poison the string params downstream)
    @dep_srcs = @name + "\t" + root + "\t" + gem_version_of(root)
    @dep_records.split("\n").each do |rec|
      next if rec == ""
      f = rec.split("\t")
      # prefer a vendored copy when present
      d = vendored_dir(root, f)
      @dep_paths.push(d)
      @dep_srcs += "\n" + f[0] + "\t" + d + "\t" + f[2]
    end
  end

  # a `spin vendor` stopped between its two renames left the copy set aside
  def restore_vendored(root)
    vg = File.join(root, "vendor/packages")
    return unless File.directory?(vg)
    begin
      entries = Dir.children(vg)
    rescue SystemCallError => err
      $stderr.puts "spin: warning: cannot read " + vg + ": " + err.message
      return
    end
    entries.each do |e|
      next unless e.start_with?(".") && e.end_with?(".old")
      dst = File.join(vg, e[1..-5].to_s)
      next if File.exist?(dst)
      begin
        File.rename(File.join(vg, e), dst)
      rescue StandardError => err
        # (a running `spin vendor` may have finished its swap meanwhile)
        $stderr.puts "spin: warning: cannot restore " + dst + ": " + err.message unless File.exist?(dst)
      end
    end
  end

  # The directory a build reads for the record `f`: the vendored copy when
  # there is one, unless it is another package's (the resolver's pick then
  # stands) or is stamped with another commit than the resolved.
  def vendored_dir(root, f)
    # a path dependency is read live; its copy stands in for an emptied one
    # (a submodule that is not checked out)
    return f[1] if f[3] == "path" && !Dir.children(f[1]).empty?
    if f[3] == "path"
      copy = emptied_copy(root, f[0])
      return copy != "" ? copy : f[1]
    end
    vd = File.join(root, "vendor/packages", f[0] + "-" + f[2])
    return f[1] unless File.directory?(vd)
    said = manifest_name(vd)
    return f[1] unless said == "" || said == f[0] || said == manifest_name(f[1])
    us = f[4].split("\x01")
    sha = us.length > 1 ? us[1] : ""
    return vd if sha == ""
    st = File.join(vd, ".spin-sha")
    return File.read(st).strip == sha ? vd : f[1] if File.exist?(st)
    # (the resolver has said it for a copy it took itself)
    $stderr.puts "spin: warning: vendor/packages/" + File.basename(vd) + " has no .spin-sha; using it unchecked" if vd != f[1]
    vd
  end

  # The source a carried-C object was compiled from, or "" when there is no
  # telling. A bundled package (the compiler's own packages/) compiles beside
  # its source. A dependency compiles into the shared object cache, one
  # directory per native_objs_key whose layout mirrors the
  # package tree -- so the object's path below that directory names its source
  # within the package. `_mt` marks the threaded variant of one source file.
  def native_source_for(obj)
    base = File.basename(obj)
    stem = base[0, base.length - 2]
    stem = stem[0, stem.length - 3] if stem.length > 3 && stem[stem.length - 3, 3] == "_mt"
    beside = File.join(File.dirname(obj), stem + ".c")
    return beside if File.exist?(beside)
    @dep_srcs.split("\n").each do |s|
      f = s.split("\t")
      key = "/" + native_objs_key(f[0], f[1], f[2]) + "/"
      at = obj.index(key)
      next if at.nil?
      rel = obj[(at + key.length)..-1].to_s
      rel = rel[0, rel.length - 2]
      rel = rel[0, rel.length - 3] if rel.length > 3 && rel[rel.length - 3, 3] == "_mt"
      src = File.join(f[1], rel + ".c")
      return src if File.exist?(src)
    end
    ""
  end

  # A dep package's native object as "name\tdir\trel": the package, its
  # source tree, and the source's path in it without ".c". "" for an object
  # that is not a dep's (a bundled package's sits beside its source).
  def native_source_parts(obj)
    @dep_srcs.split("\n").each do |s|
      f = s.split("\t")
      key = "/" + native_objs_key(f[0], f[1], f[2]) + "/"
      at = obj.index(key)
      next if at.nil?
      rel = obj[(at + key.length)..-1].to_s
      rel = rel[0, rel.length - 2]
      rel = rel[0, rel.length - 3] if rel.length > 3 && rel[rel.length - 3, 3] == "_mt"
      return f[0] + "\t" + f[1] + "\t" + rel if File.exist?(File.join(f[1], rel + ".c"))
    end
    ""
  end

  # Transitive [dependencies] of the package at `start_dir`, resolved against
  # @dep_srcs, as newline-packed "name\tdir" records in breadth-first order.
  def pkg_deps_of(start_dir)
    by_name = { "" => "" }
    @dep_srcs.split("\n").each do |s|
      next if s == ""
      f = s.split("\t")
      by_name[f[0]] = f[1]
    end
    out = ""
    seen = { "" => "" }
    queue = [start_dir]
    while queue.length > 0
      cur = queue.shift.to_s
      mf = File.join(cur, "spin.toml")
      next unless File.exist?(mf)
      toml = TomlDoc.parse(File.read(mf))
      toml.table_keys("dependencies").each do |dep|
        next if seen.key?(dep)
        seen[dep] = "1"
        dd = by_name.key?(dep) ? by_name[dep] : ""
        next if dd == "" || dd == start_dir
        out += "\n" unless out == ""
        out += dep + "\t" + dd
        queue.push(dd)
      end
    end
    out
  end

  # carried native C across the root package and every resolved dep (M2)
  def native_objs
    objs = []
    @dep_srcs.split("\n").each do |s|
      f = s.split("\t")
      native_objs_for(f[0], f[1], f[2], pkg_deps_of(f[1])).each { |o| objs.push(o) }
    end
    objs
  end

  # declared [[build]] steps across the root package and every resolved dep:
  # runs (or reuses) each package's native build and returns the expanded
  # `[native] libs` link inputs, newline-packed. Memoized -- the staleness
  # check and compile() both consult it, and a cached build is cheap but a
  # cold one is not.
  def native_build_libs
    return @native_build_libs if @native_build_libs != nil
    libs = ""
    @dep_srcs.split("\n").each do |s|
      f = s.split("\t")
      cf = @dep_features.key?(f[0]) ? @dep_features[f[0]] : ""
      got = native_build_libs_for(f[0], f[1], f[2], cf)
      next if got == ""
      libs += "\n" unless libs == ""
      libs += got
    end
    @native_build_libs = libs
    libs
  end

  # The helper is self-hosted, so an explicit extension recipe needs no
  # host CRuby. Only projects declaring extensions execute a recorder.
  def cext_flags
    return @cext_flags if @cext_flags != nil
    flags = ""
    @dep_srcs.split("\n").each do |record|
      fields = record.split("\t")
      manifest = File.join(fields[1], "spin.toml")
      doc = File.file?(manifest) ? TomlDoc.parse(File.read(manifest)) : TomlDoc.new
      next if doc.tables("cext").empty? && Dir.glob(File.join(fields[1], "ext/**/extconf.rb")).empty?
      compiler = spinel_bin
      compiler = which(compiler) unless compiler.include?("/")
      helper = File.join(File.dirname(compiler), "spinel-cext-build")
      spin_die("C extension builder is missing: " + helper) unless File.executable?(helper)
      cache = native_cache_dir("cext-" + fields[0] + "-" + fields[2] + fetched_rev(fields[1]))
      output_dirs = []
      native_build_libs_for(fields[0],fields[1],fields[2],@dep_features[fields[0]] || "", output_dirs)
      build_output = output_dirs.empty? ? "" : output_dirs[0]
      Dir.mktmpdir("spin-cext-") do |scratch|
        output = File.join(scratch, "flags")
        pid = Process.spawn({"SPIN_CEXT_BUILD_OUT" => build_output}, helper, "--flags", fields[1], cache, native_cc, out: output)
        _, status = Process.waitpid2(pid)
        spin_die("C extension build failed: " + fields[0]) unless status.success?
        File.read(output).split("\n").each do |line|
          pair = line.split("\t", 2)
          spin_die("invalid C extension build output") unless pair.length == 2
          if pair[0] == "include"
            flags += " -I " + sh_single_quote(pair[1])
          elsif pair[0] == "link"
            link_input(pair[1])
            flags += " --link " + sh_single_quote(pair[1])
          else
            spin_die("invalid C extension build output: " + pair[0])
          end
        end
      end
    end
    @cext_flags = flags
    flags
  end

  # A path among the flags, quoted for a shell and remembered for `spin flags`.
  def noted_word(s)
    q = flag_word(s)
    return q if q == s
    @quoted.push(q + "\x01" + s)
    s.each_char do |c|
      @as_written = false if " \t\n|&;<>$`\\\"*?[".include?(c)
    end
    @as_written = false if s.start_with?("~") || s.start_with?("#")
    q
  end

  # What `spin flags` prints. A $(...) splits it at blanks and reads no quotes,
  # so a path with ( ) or a quote is printed as it is, unless something else in
  # the line needs a shell to read the quoting.
  def printed_flags
    f = compile_flags
    return f unless @as_written
    plain = f
    @quoted.each do |pair|
      q, s = pair.split("\x01")
      plain = plain.sub(q) { s }
    end
    plain.each_char do |c|
      return f if "\\$`;&|<>\"".include?(c)
    end
    plain
  end

  # The compiler inputs are shared by every target in one project invocation.
  # Resolve them lazily so a cached build need not scan or build carried C.
  def compile_flags
    return @compile_flags if @compile_flags != nil
    # Inside a spin project the dependency universe is fully known (manifest +
    # lock), so an unresolvable require is a bug, not a maybe: flip the
    # compiler's strict require from warning to hard error. This also makes
    # stdlib features require-only, i.e. CRuby-style `require "stringio"`
    # before use.
    @quoted = []
    @as_written = true
    f = "--strict-require"
    @dep_paths.each { |d| dependency_roots(d).each { |path| f += " -I " + noted_word(path) } }
    f += " -I " + noted_word(@root)
    # The extractor walks directories recursively. Pass each source tree
    # separately so it cannot walk back into the project's build/ directory.
    each_rbs_tree do |path, sigs, whole|
      own = sigs.reject do |p|
        emitted = spinel_emitted_rbs?(p)
        if emitted
          rel = p.start_with?(@root + "/") ? p[@root.length + 1..-1].to_s : p
          $stderr.puts "spin: " + rel + " is spinel's --emit-rbs output and does NOT seed the build."
          $stderr.puts "spin:   delete its first line to declare its signatures as this package's."
        end
        emitted
      end
      if whole && own.size == sigs.size
        f += " --rbs #{sh_word(path)}"
      else
        own.each { |p| f += " --rbs #{sh_word(p)}" }
      end
    end
    # Reading these compiles any carried C and runs any declared native build
    # that is not already cached, which is what makes the --link paths real.
    f += cext_flags
    @linked_objs = native_objs
    @linked_objs.each { |o| f += " --link " + noted_word(link_input(o)) }
    native_build_libs.split("\n").each { |l| f += " --link " + noted_word(link_input(l)) if l != "" }
    # The allocator the manifest asked for, as an ordinary link input. Declared
    # and missing is a hard link error, deliberately: the manifest states what
    # the program needs, and an unmet statement should fail the way an
    # unresolvable dependency does rather than quietly building something
    # slower than what was asked for. Ordering is free -- this is a whole -l,
    # not an object the earlier ones resolve symbols against.
    f += " --link -l" + @allocator if @allocator != "" && @allocator != "system"
    # Where that library is, beside it: the directory travels with the library
    # it qualifies, so a driver that compiles with `spin flags` links what
    # `spin build` links. A directory of plain path characters is printed bare,
    # which a `$(spin flags)` splits correctly; any other is one quoted word.
    allocator_library_dirs(self).each { |d| f += " --link " + sh_word("-L" + d) }
    @compile_flags = f
    f
  end

  # Bundler's installed gems describe the CRuby copies. Packages selected
  # by spin.toml supply their own signatures.
  def bundled_gem_dirs(root)
    paths = ["vendor/bundle", ENV["BUNDLE_PATH"].to_s]
    config = File.join(root, ".bundle/config")
    if File.file?(config)
      File.read(config).split("\n").each do |line|
        next unless line.start_with?("BUNDLE_PATH:")
        path = line[12..-1].to_s.strip
        if (path.start_with?('"') && path.end_with?('"')) || (path.start_with?("'") && path.end_with?("'"))
          path = path[1...-1].to_s
        end
        paths.push(path)
      end
    end
    dirs = []
    paths.each do |path|
      next if path == ""
      dir = File.expand_path(path, root)
      next unless File.directory?(dir)
      real = File.realpath(dir)
      dirs.push(real) if real.start_with?(root + "/")
    end
    dirs
  end

  def add_rbs_skip(skip, path, guard)
    unless guard == path || guard.start_with?(path + "/")
      skip.push(path)
    end
    return unless File.exist?(path)
    begin
      real = File.realpath(path)
    rescue SystemCallError
      return
    end
    return if real == path || guard == real || guard.start_with?(real + "/")
    skip.push(real)
  end

  def rbs_skipped?(real, skip, vpkgs, vpkgs_allow)
    skip.each do |s|
      return true if real == s || real.start_with?(s + "/")
    end
    if vpkgs_allow != "" && real.start_with?(vpkgs + "/") && real != vpkgs_allow && !real.start_with?(vpkgs_allow + "/")
      return true
    end
    false
  end

  # Match the extractor's directory walk. A recursive glob skips directory
  # symlinks. Track ancestors along this path so a link back up cannot loop.
  # If we prune part of the tree, pass individual files to the extractor.
  def collect_rbs(dir, ancestors, files, skip, skip_lex, seen, vpkgs, vpkgs_allow)
    begin
      real = File.realpath(dir)
      return false if ancestors.include?(real) || seen.key?(real) || rbs_skipped?(real, skip, vpkgs, vpkgs_allow)
      entries = Dir.children(dir)
    rescue SystemCallError
      # Like the extractor, skip directories we cannot open.
      return false
    end
    seen[real] = true
    ancestors.push(real)
    whole = true
    entries.sort.each do |name|
      next if name.start_with?(".")
      path = File.join(dir, name)
      if skip_lex.include?(path) && (File.directory?(path) || File.symlink?(path))
        whole = false
        next
      end
      if File.directory?(path)
        whole = false unless collect_rbs(path, ancestors, files, skip, skip_lex, seen, vpkgs, vpkgs_allow)
      elsif name.end_with?(".rbs") && File.file?(path)
        files.push(path)
      end
    end
    ancestors.pop
    whole
  end

  # Walk the project tree outside build/, vendor/packages/, and Bundler's
  # installed gems, then each selected dependency tree in @dep_paths so a
  # live path dependency uses its own signatures and excludes a stale
  # vendored copy.
  def each_rbs_tree
    root = File.realpath(@root)
    bundled_dirs = bundled_gem_dirs(root)
    vpkgs_path = File.join(root, "vendor/packages")
    vpkgs = vpkgs_path
    if File.exist?(vpkgs_path)
      begin
        vpkgs = File.realpath(vpkgs_path)
      rescue SystemCallError
      end
    end
    dep_dirs = []
    dep_reals = []
    selected_roots = [root]
    @dep_paths.each do |d|
      begin
        real = File.realpath(d)
      rescue SystemCallError
        next
      end
      dep_dirs.push(d)
      dep_reals.push(real)
      selected_roots.push(real) unless selected_roots.include?(real)
    end
    seen = { root => true }
    root_skip = []
    add_rbs_skip(root_skip, File.join(root, "build"), root)
    add_rbs_skip(root_skip, vpkgs_path, root)
    bundled_dirs.each { |bd| add_rbs_skip(root_skip, bd, root) }
    root_ancestors = [root]
    selected_roots.each do |r|
      next if r == root
      if root.start_with?(r + "/")
        root_ancestors.push(r)
      else
        root_skip.push(r)
      end
    end
    root_skip_lex = [File.join(@root, "build"), File.join(File.join(@root, "vendor"), "packages")]
    Dir.children(@root).sort.each do |name|
      next if name == "build" || name.start_with?(".")
      path = File.join(@root, name)
      if File.directory?(path)
        sigs = []
        whole = collect_rbs(path, root_ancestors, sigs, root_skip, root_skip_lex, seen, vpkgs, "")
        yield path, sigs, whole unless sigs.empty?
      elsif name.end_with?(".rbs") && File.file?(path)
        yield path, [path], true
      end
    end
    i = 0
    while i < dep_dirs.length
      d = dep_dirs[i]
      real = dep_reals[i]
      i += 1
      next if seen.key?(real)
      in_vpkgs = real.start_with?(vpkgs + "/")
      dep_skip = []
      add_rbs_skip(dep_skip, File.join(real, "build"), real)
      add_rbs_skip(dep_skip, File.join(real, "vendor/packages"), real)
      add_rbs_skip(dep_skip, File.join(root, "build"), real)
      add_rbs_skip(dep_skip, vpkgs_path, real) unless in_vpkgs
      bundled_dirs.each { |bd| add_rbs_skip(dep_skip, bd, real) }
      dep_ancestors = []
      dep_ancestors.push(root) unless root == real
      dep_ancestors.push(vpkgs) unless vpkgs == real
      bundled_dirs.each do |bd|
        dep_ancestors.push(bd) if real.start_with?(bd + "/") && !dep_ancestors.include?(bd)
      end
      selected_roots.each do |r|
        next if r == real
        if real.start_with?(r + "/")
          dep_ancestors.push(r) unless dep_ancestors.include?(r)
        else
          dep_skip.push(r)
        end
      end
      dep_skip_lex = [File.join(d, "build"), File.join(File.join(d, "vendor"), "packages")]
      sigs = []
      whole = collect_rbs(d, dep_ancestors, sigs, dep_skip, dep_skip_lex, seen, vpkgs, in_vpkgs ? real : "")
      yield d, sigs, whole unless sigs.empty?
    end
  end

  def seed_sigs
    files = []
    each_rbs_tree do |_, sigs, _whole|
      sigs.each { |p| files.push(p) unless spinel_emitted_rbs?(p) }
    end
    files.sort
  end

  # The carried C's objects compile_flags links, a line each with the time of
  # both variants: a change of flags compiles them again at the same path.
  def linked_obj_times
    flags = compile_flags
    list = String.new
    return list if flags == ""
    @linked_objs.each do |o|
      [o, o[0..-3] + "_mt.o"].each do |path|
        m = File.mtime(path)
        list << "object " << path << " " << m.to_i.to_s << "." << m.nsec.to_s << "\n"
      end
    end
    list
  end

  def dep_records
    @dep_records
  end

  def bins
    out = []
    bd = File.join(@root, "bin")
    return out unless File.directory?(bd)
    Dir.glob(bd + "/*.rb").each do |path|
      out.push(File.basename(path)[0..-4])
    end
    out
  end

  def tests
    out = []
    td = File.join(@root, "test")
    return out unless File.directory?(td)
    Dir.glob(td + "/*.rb").each do |path|
      out.push(File.basename(path))
    end
    out
  end
end

# --- staleness (newest input mtime vs output mtime) --------------------------

# Is a file of this name, not a .rb one, a source of an executable?
def other_source?(e)
  e.end_with?(".rbs") || e.end_with?(".c") || e.end_with?(".h") || e == "spin.toml"
end

# The paths of those files under dir, a line each, in the scan newest_mtime
# makes: one deleted has no time left, and is missing here.
def other_sources(dir, skip = nil)
  list = String.new
  Dir.children(dir).sort.each do |e|
    next if e.start_with?(".") || e == "build" || e == "vendor" || e == skip
    path = File.join(dir, e)
    if File.directory?(path)
      list << other_sources(path)
    elsif other_source?(e)
      list << "source " << path << "\n"
    end
  end
  list
end

# Return the newest source/configuration mtime, excluding generated, vendored,
# and hidden directories from the recursive project scan. `skip` names a
# child of dir left out: the project's test/ for an executable, which no
# bin/*.rb requires (a test edit rebuilt every executable). A directory's own
# time counts too: a file deleted from it leaves no time of its own. rb: false
# leaves the .rb files out, and the directories' times, which a new .rb moves.
def newest_mtime(dir, newest, skip = nil, rb: true)
  Dir.children(dir).each do |e|
    next if e.start_with?(".")   # .git and friends
    p2 = File.join(dir, e)
    next if e == "build" || e == "vendor" || e == skip
    if File.directory?(p2)
      m = rb ? File.mtime(p2).to_i : 0
      newest = m if m > newest
      newest = newest_mtime(p2, newest, rb: rb)
    elsif (rb && e.end_with?(".rb")) || other_source?(e)
      m = File.mtime(p2).to_i
      newest = m if m > newest
    end
  end
  newest
end

# Resolve the compiler and available runtime archives in driver search order.
# These are shared prerequisites for cached outputs and external build systems.
def toolchain_deps
  sb = spinel_bin
  found = which(sb)
  sb = File.realpath(found) if found != ""
  deps = [sb]
  # Match the compiler driver's installed and checkout layouts, in that
  # order: <compiler-dir>/lib, then <compiler-dir>/../lib.
  dir = File.expand_path("..", sb)
  rt = File.join(dir, "lib")
  rt = File.expand_path("../lib", dir) unless File.file?(File.join(rt, "libspinel_rt.a"))
  ["libspinel_rt.a", "libspinel_rt_mt.a", "libspinel_rt_nogc.a", "libspinel_rt_mt_nogc.a",
   "libspinel_cext_rt.a", "libspinel_cext_rt_mt.a"].each do |name|
    path = File.join(rt, name)
    deps << path if File.file?(path)
  end
  deps
end

# Return the newest project, dependency, compiler, or runtime archive mtime
# so build and test caches invalidate after runtime-only toolchain updates.
# The executables' inputs leave the project's test/ out (tests: false); the
# test binaries' take it.
# rb: false is for an executable whose own .rb files the compiler names, and
# whose other sources are listed (build_inputs).
def inputs_mtime(prj, tests: true, rb: true)
  newest = newest_mtime(prj.root, 0, tests ? nil : "test", rb: rb)
  prj.dep_paths.each do |d|
    m = rb ? File.mtime(d).to_i : 0
    newest = m if m > newest
    newest = newest_mtime(d, newest, rb: rb)
  end
  # Runtime-only changes relink the archives without changing the compiler.
  # Use the same prerequisites we hand external builds through flags --deps.
  toolchain_deps.each do |path|
    newest = File.mtime(path).to_i if File.file?(path) && File.mtime(path).to_i > newest
  end
  newest
end

# What executable `entry` is built from: the command that compiles it, whose
# paths name the C extensions' configurations by content, and the compiler's
# load graph (it parses the program and stops), which names each .rb file the
# program loads and what each of its requires resolves to, the objects of
# carried C, and the names of the other sources. "" when the graph does not
# name every file: a require whose path is computed, or a program that does
# not parse.
def build_inputs(prj, entry, out, extra)
  tmp = ENV["TMPDIR"].to_s
  tmp = shared_tmp if tmp == ""
  dump = File.join(tmp, "spin-load-graph-#{Process.pid}.out")
  ok = system("#{compile_cmd(prj, entry, "/dev/null", "--dump-load-graph")} > #{sh_word(dump)} 2>/dev/null")
  graph = File.exist?(dump) ? File.read(dump) : ""
  File.unlink(dump) if File.exist?(dump)
  return "" unless ok
  graph.split("\n").each { |l| return "" if l.start_with?("site ") && l.end_with?(" -> set") }
  others = other_sources(prj.root, "test")
  prj.dep_paths.each { |d| others += other_sources(d) }
  prj.seed_sigs.each { |p| others += "file rbs " + p + "\n" }
  compile_cmd(prj, entry, out, extra) + "\n" + prj.linked_obj_times + others + graph
end

# The newest mtime of the .rb and .rbs files build_inputs names, -1 when one is
# missing.
def loaded_mtime(inputs)
  newest = -1
  inputs.split("\n").each do |l|
    next unless l.start_with?("file ")
    path = l.split(" ", 3)[2]
    return -1 unless File.file?(path)
    m = File.mtime(path).to_i
    newest = m if m > newest
  end
  newest
end

# --- build -------------------------------------------------------------------

# The spinel command line for one entry, also collected by spin test.
def compile_cmd(prj, entry, out, extra)
  cmd = sh_word(spinel_bin) + " " + sh_word(entry) + " " + prj.compile_flags
  cmd += " #{extra}" if extra != ""
  # `spin build --debug` / `-g` (or SPIN_DEBUG=1) forwards the compiler's
  # debug build (#line + -g -O0) so the emitted binary is steppable in
  # lldb/gdb; without it there is no way to get a debuggable build through
  # spin (it always compiles release).
  cmd += " --debug" if ENV["SPIN_DEBUG"].to_s != ""
  cmd += " -o " + sh_word(out)
  cmd
end

# The allocator links as a bare -l<name> (Project#compile_flags), which the linker looks
# for only in its default directories -- and a package manager's are not
# always among them: Homebrew on Apple Silicon installs jemalloc under
# /opt/homebrew/lib, which Apple's ld does not search, so a manifest naming a
# library that IS installed failed with "library 'jemalloc' not found".
# pkg-config knows where it is; its -L directories go into the flags as
# --link -L<dir>. Empty when the manifest names no allocator, pkg-config is
# not installed, or it does not know the library -- the link then fails as
# before, which is still the intended answer for an allocator that is
# genuinely missing. Only the link sees them: the compiler leaves a -L out of
# its build report, so `spin pack` writes no host path into what it packs.
def allocator_library_dirs(prj)
  dirs = []
  lib = prj.allocator
  return dirs if lib == "" || lib == "system"
  return dirs if which("pkg-config") == ""
  tmp = ENV["TMPDIR"].to_s
  tmp = shared_tmp if tmp == ""
  out = File.join(tmp, "spin-pkg-config-#{Process.pid}.out")
  # An argument vector, no shell: neither the name nor $TMPDIR is parsed.
  pid = Process.spawn("pkg-config", "--libs-only-L", lib, out: out, err: File::NULL)
  _, status = Process.waitpid2(pid)
  flags = File.exist?(out) ? File.read(out) : ""
  File.unlink(out) if File.exist?(out)
  return dirs unless status.success?
  pkg_config_words(flags).each { |f| dirs.push(f[2, f.length - 2]) if f.start_with?("-L") && f.length > 2 }
  dirs
end

# s as one shell word: bare when every character is a plain path character,
# single-quoted otherwise.
def sh_word(s)
  plain = s != ""
  s.each_char do |c|
    ok = (c >= "a" && c <= "z") || (c >= "A" && c <= "Z") || (c >= "0" && c <= "9") ||
         c == "_" || c == "." || c == "+" || c == "-" || c == "/" || c == ":" || c == "," || c == "@" || c == "="
    plain = false unless ok
  end
  plain ? s : sh_single_quote(s)
end

# A name -l takes: letters, digits and _ . + -. Anything else in
# `[package] allocator` would reach the shell as syntax rather than a name.
def library_name?(s)
  return false if s == ""
  s.each_char do |c|
    ok = (c >= "a" && c <= "z") || (c >= "A" && c <= "Z") || (c >= "0" && c <= "9") ||
         c == "_" || c == "." || c == "+" || c == "-"
    return false unless ok
  end
  true
end

# pkg-config's output split the way it writes it: a space inside a path is
# escaped as "\ ", so a backslash takes the next character literally and only
# unescaped whitespace separates words. A plain split(" ") cut
# -L/opt/custom\ libs in two, and the allocator then failed to link.
def pkg_config_words(s)
  words = []
  cur = String.new   # appended below; a "" literal is frozen under spinel
  esc = false
  s.each_char do |c|
    if esc
      cur << c
      esc = false
    elsif c == "\\"
      esc = true
    elsif c == " " || c == "\t" || c == "\n"
      words.push(cur) if cur != ""
      cur = String.new
    else
      cur << c
    end
  end
  words.push(cur) if cur != ""
  words
end

# One shell word whatever s holds: single-quoted, with each ' written as '\''.
# An inherited LIBRARY_PATH such as /opt/John's libs closed the quote early.
def sh_single_quote(s)
  q = String.new
  q << "'"
  s.each_char do |c|
    if c == "'"
      q << "'\\''"
    else
      q << c
    end
  end
  q << "'"
  q
end

# The hint belongs to ONE failure -- a require nothing provides, which
# `spin add` fixes -- and it used to be printed for every one. On a parse
# error or a type error it was the last line the reader saw and it pointed
# away from the fix (#4136). So the compiler's stderr is captured, replayed,
# and read: the hint follows only when the failure it describes is the one
# that happened.
#
# Capturing costs the live interleaving of compiler warnings with the rest of
# the build output; they arrive together at the end of this target instead.
# That is the price of knowing what the failure was, and warnings are read
# after a build rather than during one.
def compile(prj, entry, out, extra)
  tmp = ENV["TMPDIR"].to_s
  tmp = shared_tmp if tmp == ""
  err = File.join(tmp, "spin-compile-#{Process.pid}.err")
  # The compiler's stderr ends up in `text` either way -- in non-verbose
  # mode by redirecting to a file and reading it after; in verbose mode by
  # spawning with a pipe, streaming each chunk to the operator live, and
  # accumulating it. `text` is then used below for the "cannot load such
  # file" hint. The verbose branch keeps the existing live-streaming
  # behaviour (#4136 in spirit) and the hint check still works.
  text = String.new   # appended below; a "" literal is frozen under spinel
  if $spin_verbose
    # run_command echoes the cmd, streams stderr live, and (with text:)
    # captures the same stderr for the "cannot load such file" hint
    # check below.
    ok = run_command(compile_cmd(prj, entry, out, extra), text: text)
  else
    ok = system(compile_cmd(prj, entry, out, extra) + " 2>" + sh_word(err))
    text = File.exist?(err) ? File.read(err) : ""
    $stderr.print text unless text.empty?
    File.unlink(err) if File.exist?(err)
  end
  unless ok
    if text.include?("cannot load such file")
      $stderr.puts "spin: build failed (hint: an unresolved require may need a dependency: spin add <name> --path <dir>)"
    else
      $stderr.puts "spin: build failed"
    end
    exit 1
  end
end

# The compiler modes that produce no executable. `spin build` writes one to
# build/bin/<target> and compile_cmd always appends that `-o`, so these
# contradict it -- and `-c` does so silently: spinel honours both flags and
# writes C SOURCE over the executable's path, which keeps its executable bit
# while the build reports success (#4098).
EMIT_ONLY_FLAGS = ["-c", "-S", "--emit-rbs", "--emit-types",
                   "--emit-symbol-map", "--dump-ast"]

# The words after `--` of `spin build` and `spin test`, each one shell word
# (sh_word), for the compile command's /bin/sh: `-- -I 'inc dir'` is one
# directory
def compiler_words(args)
  args.map { |a| sh_word(a) }.join(" ")
end

# Dies on an emit-only flag among the words after `--` of `spin <cmd>`,
# which writes its executables under dest.
def refuse_emit_only(words, cmd, dest)
  words.each do |a|
    if EMIT_ONLY_FLAGS.include?(a)
      spin_die("`#{a}` produces no executable, and `spin #{cmd}` writes one to " \
               "#{dest} -- run the compiler directly for that")
    end
  end
end

def pack_copy(src, dst)
  File.write(dst, File.read(src))
end

def pack_mkdir(d)
  Dir.mkdir(d) unless Dir.exist?(d)
end

# What a package's C includes: headers, and the `.inc` / `.def` tables C code
# includes by the same rule (cmark's entities.inc). Skip spin's own build/ and
# vendor/packages/ outputs so packing two executables of one package does not
# nest earlier packs into later ones.
def pack_copy_headers(src_dir, outdir, pdir)
  abs_out = File.expand_path(outdir)
  ["*.h", "*.inc", "*.def"].each do |pat|
    Dir.glob(File.join(src_dir, "**", pat)).each do |hf|
      rel = hf[(src_dir.length + 1)..-1].to_s
      next if rel.start_with?("build/") || rel.start_with?("vendor/packages/")
      next if File.expand_path(hf).start_with?(abs_out + "/")
      hd = File.join(outdir, pdir, rel)
      mkdir_p_path(File.dirname(hd))
      pack_copy(hf, hd)
    end
  end
end

# `spin pack`: a directory that builds the program from C alone -- no spinel,
# no spin, a C compiler and make.
#
# The recipe is DERIVED rather than written. `spinel --print-build` reports the
# ingredients the program REQUIRES -- its defines, include paths, libraries and
# link inputs -- and the Makefile below is those with their paths rewritten to
# the pack's own. A second copy of the build knowledge would drift, and a
# drifted copy breaks only on the machine the pack was sent to, which is the
# least diagnosable place for it to break.
#
# What the compiler does NOT report, and what this therefore does not carry, is
# which cc to run or how this particular build was run. Those are the
# recipient's: someone cross-compiling for another target brings their own
# toolchain and their own optimisation, and would not thank us for a Makefile
# carrying our -Werror, our diagnostic formatting and our linker's spelling of
# section GC. CC and CFLAGS below are defaults, not decisions.
#
# The runtime ships as SOURCE, not as the .a. That is not thoroughness: the
# generated C includes the runtime headers, and 270 of the runtime's functions
# are `static inline` in them, so the recipient compiles 16,765 lines of
# runtime either way. Shipping the .a would save the .c files and cost the
# thing the pack is for -- an archive is built for one platform and one set of
# defines (SP_THREADS above all), and a mismatched one links and then misbehaves
# at run time, because the generated TU writes its own externs and nothing
# cross-checks them.
# The probe's `#include` is spelled with printf's octal escape, so that no `#`
# reaches the Makefile at all. There is no spelling of a literal one that every
# make reads alike: before 4.3 a `#` inside a function invocation starts a
# comment and has to be written `\#`, and 4.3 both stopped treating it as a
# comment and stopped unescaping it, so `\#` resolves to a backslash and a hash
# there. The pack builds with whatever make the RECIPIENT has, so it uses
# neither: `\043` is printf's, not make's, and every version passes it through
# untouched to a printf that writes the same byte.
# The make-time check a THREADED pack carries. The program uses Thread, so its
# runtime is compiled with -DSP_THREADS and needs pthread from the compiler
# that builds it -- the recipient's $(CC), which may be a cross compiler for a
# target that has none. The packer's host says nothing about that, so the
# question is asked where the answer lives: a compile-and-link probe with
# $(CC), and a make error naming the reason, in place of the pthread.h error
# forty files into the build. A pack of a program without threads carries no
# probe and needs no pthread.
def pack_pthread_probe(name)
  "# This program uses Thread, so its runtime needs pthread from $(CC)'s target.\n" \
  "# Asked of $(CC) itself: a cross compiler for a target without pthread must\n" \
  "# say so here, not forty files in.\n" \
  "SP_PTHREAD := $(shell printf '\\043include <pthread.h>\\nstatic void *f(void *a){return a;}\\nint main(void){pthread_t t;return pthread_create(&t,0,f,0)!=0;}\\n' > .sp_pthread_probe.c && $(CC) -pthread .sp_pthread_probe.c -o .sp_pthread_probe >/dev/null 2>&1 && echo yes; rm -f .sp_pthread_probe.c .sp_pthread_probe)\n" \
  "ifneq ($(SP_PTHREAD),yes)\n" \
  "$(error #{name} uses Thread (Thread/Mutex/Queue/...) and $(CC) has no pthread: it cannot be built for this target)\n" \
  "endif\n"
end

def cmd_pack(prj, targets, outdir)
  bins = prj.bins
  spin_die("no bin/*.rb executables to pack") if bins.empty?
  targets = bins if targets.empty?
  spin_die("pack takes one executable at a time; got #{targets.length}") if targets.length > 1
  name = targets[0]
  spin_die("no such executable: bin/#{name}.rb") unless bins.include?(name)
  entry = File.join(prj.root, "bin", name + ".rb")

  outdir = File.join(prj.root, "build", "pack", name) if outdir == ""
  system("rm -rf " + sh_word(outdir))
  pack_mkdir(File.join(prj.root, "build"))
  pack_mkdir(File.join(prj.root, "build", "pack"))
  # the requested --out may be anywhere; make its parents the cheap way
  system("mkdir -p " + sh_word(outdir))
  pack_mkdir(File.join(outdir, "src"))
  pack_mkdir(File.join(outdir, "lib"))
  pack_mkdir(File.join(outdir, "lib", "regexp"))
  pack_mkdir(File.join(outdir, "lib", "regexp", "shim"))
  pack_mkdir(File.join(outdir, "lib", "regexp", "shim", "mruby"))
  pack_mkdir(File.join(outdir, "native"))

  # One compiler run writes the C and reports the build ingredients: `-c` and
  # `--print-build` compose. Two runs (the C, then the report) repeated the
  # whole front end for a few lines the first run already knew (#4456).
  flags = prj.compile_flags
  cfile = File.join(outdir, "src", name + ".c")
  tmp = ENV["TMPDIR"].to_s
  tmp = shared_tmp if tmp == ""
  ccf = File.join(tmp, "spin-pack-#{Process.pid}.build")
  unless system(sh_word(spinel_bin) + " " + sh_word(entry) + " " + flags + " -c --force --print-build -o " + sh_word(cfile) + " > " + sh_word(ccf))
    system("rm -f " + sh_word(ccf))
    spin_die("pack: the compiler could not translate bin/#{name}.rb")
  end
  report = File.read(ccf)
  system("rm -f " + sh_word(ccf))

  # Read the report. One line per ingredient, `kind value`, so this is a split
  # on the first space and nothing more -- the previous shape of this was a
  # quote-aware shell splitter followed by a classifier that sorted tokens back
  # into the categories they had been assembled from, which is what a command
  # line costs when the consumer is a program.
  #
  # The runtime sources take the same defines and cflags as the generated TU:
  # a threaded program needs -DSP_THREADS when compiling the runtime as much as
  # when compiling its own translation unit, and the generated code writes its
  # own externs, so a mismatch there links and then misbehaves rather than
  # failing.
  cflags = ""
  libs = ""
  natives = ""
  rtdir = ""
  threaded = false   # the program uses Thread: its runtime needs pthread on the recipient
  pack_pkgs = []     # packages with a compile rule in the pack's Makefile
  pack_hdr_pkgs = [] # packages whose headers are already in the pack
  pkg_rules = ""     # one compile rule per package: its root and its deps' on -I
  report.each_line do |ln|
    ln = ln.chomp
    sp = ln.index(" ")
    next if sp.nil?
    kind = ln[0, sp]
    val = ln[(sp + 1)..-1].to_s
    next if val == ""
    if kind == "define" || kind == "cflag"
      cflags += " " + val
      threaded = true if val == "-DSP_THREADS"
    elsif kind == "lib"
      # -lcrypt and -landroid-execinfo are the ingredients the compiler
      # reports for ITS platform rather than the program's: String#crypt is
      # libc crypt(3), which glibc ships as a separate library and Darwin
      # folds into libSystem, and Android's libc has backtrace(3) only from
      # API 33. A pack made on a Mac would omit -lcrypt and fail to link on
      # Linux, so the Makefile decides -lcrypt from the recipient's uname
      # and -landroid-execinfo by asking $(CC) instead (below).
      libs += " " + val unless val == "-lcrypt" || val == "-landroid-execinfo"
    elsif kind == "include"
      # every include pointed into the compiler's tree; the pack has its own
    elsif kind == "source"
      # the generated TU is src/<name>.c here
    elsif kind == "runtime"
      # The archive itself does not travel -- the runtime ships as source --
      # but the directory holding it is where that source lives, and asking the
      # compiler beats deriving it. This used to be <dir-of-spinel>/../lib,
      # computed from spinel_bin, which is the bare name "spinel" whenever the
      # compiler is not a sibling of spin (the PATH fallback). The arithmetic
      # then produced a directory that does not exist, every glob found nothing,
      # and `pack` reported success on a directory with no runtime in it: the
      # recipient got the first error, which is the wrong person to get it.
      rtdir = File.dirname(val)
    elsif kind == "link"
      # a package's native object. Its SOURCE is what travels; the object was
      # built for the packer's platform and the pack exists to leave that
      # behind. A `_mt` object is the threaded variant of one source file.
      parts = prj.native_source_parts(val)
      src = prj.native_source_for(val)
      if parts != ""
        # A dep's C travels in its own tree, as `spin build` compiles it:
        # the package's layout mirrored under native/<name>/ and compiled
        # with -I at its root. Flattening it lost every header outside the
        # source's own directory -- spinel-nokogiri's sources include
        # <libxml/...> from the package root -- and gave two packages'
        # `list.c` one object.
        pf = parts.split("\t")
        pdir = "native/" + pf[0]
        dst = File.join(outdir, pdir, pf[2] + ".c")
        mkdir_p_path(File.dirname(dst))
        pack_copy(src, dst)
        natives += " " + pdir + "/" + pf[2] + ".o"
        unless pack_pkgs.include?(pf[0])
          spin_die("pack: invalid package name: " + pf[0]) unless library_name?(pf[0])
          pack_pkgs.push(pf[0])
          unless pack_hdr_pkgs.include?(pf[0])
            pack_hdr_pkgs.push(pf[0])
            pack_copy_headers(pf[1], outdir, pdir)
          end
          inc = "-I" + pdir
          prj.pkg_deps_of(pf[1]).split("\n").each do |dr|
            next if dr == ""
            df = dr.split("\t")
            spin_die("pack: invalid dependency name: " + df[0]) unless library_name?(df[0])
            if df[0] == pf[0]
              spin_die("pack: dependency '#{df[0]}' collides with package '#{pf[0]}'") if df[1] != pf[1]
              next
            end
            dpdir = "native/" + df[0]
            inc += " -I" + dpdir
            unless pack_hdr_pkgs.include?(df[0])
              pack_hdr_pkgs.push(df[0])
              pack_copy_headers(df[1], outdir, dpdir)
            end
          end
          pkg_rules += pdir + "/%.o: " + pdir + "/%.c\n\t$(CC) " + inc + " $(CFLAGS) -c $< -o $@\n\n"
        end
      elsif src != ""
        stem = File.basename(src)
        stem = stem[0, stem.length - 2]
        pack_copy(src, File.join(outdir, "native", stem + ".c"))
        natives += " native/" + stem + ".o"
        Dir.glob(File.join(File.dirname(src), "*.h")).each do |hf|
          pack_copy(hf, File.join(outdir, "native", File.basename(hf)))
        end
      else
        puts "pack: warning: no source for #{File.basename(val)}; the pack will not build without it"
      end
    end
  end

  spin_die("pack: the compiler did not report where its runtime lives") if rtdir == ""
  Dir.glob(File.join(rtdir, "*.c")).each { |f| pack_copy(f, File.join(outdir, "lib", File.basename(f))) }
  Dir.glob(File.join(rtdir, "*.h")).each { |f| pack_copy(f, File.join(outdir, "lib", File.basename(f))) }
  # (a table a runtime .c includes: lib/sp_unicase_map.inc)
  Dir.glob(File.join(rtdir, "*.inc")).each { |f| pack_copy(f, File.join(outdir, "lib", File.basename(f))) }
  Dir.glob(File.join(rtdir, "regexp", "*.c")).each { |f| pack_copy(f, File.join(outdir, "lib", "regexp", File.basename(f))) }
  Dir.glob(File.join(rtdir, "regexp", "*.h")).each { |f| pack_copy(f, File.join(outdir, "lib", "regexp", File.basename(f))) }
  Dir.glob(File.join(rtdir, "regexp", "*.inc")).each { |f| pack_copy(f, File.join(outdir, "lib", "regexp", File.basename(f))) }
  # the headers the vendored mruby engine includes as <mruby.h> and
  # <mruby/string.h>: the directory shape is part of their names
  Dir.glob(File.join(rtdir, "regexp", "shim", "*.h")).each { |f| pack_copy(f, File.join(outdir, "lib", "regexp", "shim", File.basename(f))) }
  Dir.glob(File.join(rtdir, "regexp", "shim", "mruby", "*.h")).each { |f| pack_copy(f, File.join(outdir, "lib", "regexp", "shim", "mruby", File.basename(f))) }
  # lib/spinel/ is the ABI a native package compiles against -- it includes
  # <spinel/runtime.h> by that path, so the directory has to keep its name.
  if Dir.exist?(File.join(rtdir, "spinel"))
    pack_mkdir(File.join(outdir, "lib", "spinel"))
    Dir.glob(File.join(rtdir, "spinel", "*.h")).each do |f|
      pack_copy(f, File.join(outdir, "lib", "spinel", File.basename(f)))
    end
  end
  # A pack with no runtime source in it builds nowhere, and the only person who
  # would find out is the recipient. Refuse here instead.
  if Dir.glob(File.join(outdir, "lib", "*.c")).empty?
    spin_die("pack: no runtime sources under #{rtdir}")
  end

  mk = "# Generated by `spin pack`. Builds #{name} from C alone: a C compiler
"        "# and make, no spinel and no spin. Parallel-safe (`make -j`).
"        "#
"        "# CFLAGS below has two halves. The defines and the -I paths are what the
"        "# compiler REPORTED this program requires (`spinel --print-build`), and
"        "# changing them changes what gets built: a threaded program compiles its
"        "# runtime with -DSP_THREADS too, and the generated TU writes its own
"        "# externs, so a mismatch there links and then misbehaves rather than
"        "# failing. The -O2 is this Makefile's opinion and yours to change.
"        "#
"        "# CC is a default, not a decision. Cross-compiling is `make CC=<your cc>`
"        "# and the ingredients above travel unchanged -- which is the point of
"        "# them being ingredients rather than a command line. The compiler does
"        "# have to be GCC-compatible: the runtime headers use __attribute__
"        "# ((cleanup)), __COUNTER__, statement expressions and __typeof__, so
"        "# gcc and clang (including cross builds of them) work and a strict ISO C
"        "# compiler does not.
"        "CC ?= cc
"        "CFLAGS ?= -O2#{cflags} -Ilib -Ilib/regexp -Ilib/regexp/shim
"        "LIBS ?=#{libs}
"        "#{threaded ? pack_pthread_probe(name) : ""}"        "# String#crypt is libc crypt(3): a separate library on glibc, inside
"        "# libSystem on Darwin and libc on OpenBSD. The recipient's platform
"        "# decides, not the packer's.
"        "ifeq ($(filter Darwin OpenBSD,$(shell uname -s)),)
"        "LIBS += -lcrypt
"        "endif
"        "# backtrace(3), which the runtime calls, is in Android's libc from API
"        "# 33; Termux, whose clang targets an older one, has it in
"        "# libandroid-execinfo. Asked of $(CC) $(CFLAGS), as the link below
"        "# asks, since either may name a target other than this host's: the
"        "# library goes in when backtrace links with it, not without. The probe
"        "# works in a directory of its own that mktemp makes here, so a second
"        "# make at the same time, or a file of the same name, is left alone;
"        "# here and not in $TMPDIR, which a sandbox may not let it write.
"        "SP_BACKTRACE_LIB := $(shell d=$$(mktemp -d .sp_backtrace_probe.XXXXXX) || exit; printf '\\043include <execinfo.h>\\nint main(void){void *b[1];return backtrace(b,1)<0;}\\n' > $$d/p.c && ! $(CC) $(CFLAGS) $$d/p.c -o $$d/p >/dev/null 2>&1 && $(CC) $(CFLAGS) $$d/p.c -landroid-execinfo -o $$d/p >/dev/null 2>&1 && echo -landroid-execinfo; rm -rf $$d)
"        "LIBS += $(SP_BACKTRACE_LIB)
"        "
"        "RT := $(wildcard lib/*.c) $(wildcard lib/regexp/*.c)
"        "NATIVE :=#{natives}
"        "OBJS := src/#{name}.o $(RT:.c=.o) $(NATIVE)
"        "
"        "#{name}: $(OBJS)
"        "\t$(CC) $(CFLAGS) $(OBJS) $(LIBS) -o $@
"        "
"        "#{pkg_rules}%.o: %.c
"        "\t$(CC) $(CFLAGS) -c $< -o $@
"        "
"        "clean:
"        "\trm -f $(OBJS) #{name}
"        "
"        ".PHONY: clean
"
  File.write(File.join(outdir, "Makefile"), mk.gsub("\t", "	"))
  puts "pack #{name} -> #{outdir}"
  puts "  cd #{outdir} && make -j"
end

# Are the .rb and .rbs files `stamp` recorded for `out` all there, and older?
# The scan of the project leaves directories out (test/, build/, vendor/) that
# a program may load a file from. True where it recorded none.
def loaded_older?(stamp, out)
  inputs = File.exist?(stamp) ? File.read(stamp) : ""
  return true if inputs == ""
  loaded = loaded_mtime(inputs)
  loaded >= 0 && File.mtime(out).to_i > loaded
end

# Is `out` built from `inputs`, as `stamp` recorded them, and newer than all of
# them, though some .rb file of the project or of a dependency is newer still?
# The dates alone do not tell: a require resolves to another file, an old one,
# once the file it named is deleted.
def built_from?(prj, out, stamp, inputs, native)
  return false if inputs == "" || !File.exist?(stamp) || File.read(stamp) != inputs
  built = File.mtime(out).to_i
  return false unless built > native && built > inputs_mtime(prj, tests: false, rb: false)
  loaded = loaded_mtime(inputs)
  loaded >= 0 && built > loaded
end

def cmd_build(prj, targets, extra)
  bins = prj.bins
  spin_die("no bin/*.rb executables to build (a library is exercised via `spin test`)") if bins.empty?
  targets = bins if targets.empty?
  need = inputs_mtime(prj, tests: false)
  # A file deleted from the project's own directory moves only its time. Other
  # things do too (a file a program writes there): built_from? tells them apart.
  root = File.mtime(prj.root).to_i
  need = root if root > need
  # The .rbs files seed the build from the directories the scan leaves out too.
  prj.seed_sigs.each do |p|
    m = File.mtime(p).to_i
    need = m if m > need
  end
  # Declared native builds run first (vendor/ is excluded from the mtime
  # sweep, so a rebuilt artifact's own mtime is what re-triggers the link).
  native = 0
  prj.native_build_libs.split("\n").each do |l|
    next if l == ""
    m = File.mtime(l).to_i
    native = m if m > native
  end
  need = native if native > need
  Dir.mkdir(File.join(prj.root, "build")) unless Dir.exist?(File.join(prj.root, "build"))
  bindir = File.join(prj.root, "build/bin")
  Dir.mkdir(bindir) unless Dir.exist?(bindir)
  targets.each do |t|
    spin_die("no such executable: bin/#{t}.rb") unless bins.include?(t)
    exe = t + EXEEXT
    out = File.join(bindir, exe)
    # The freshness check has to know which KIND of binary is sitting there.
    # `--debug` rides an env var rather than `extra`, so without this a debug
    # build right after a release one reports "up to date" and hands back the
    # release binary -- silently, which is the one outcome a debug flag must
    # never produce. A stamp beside the binary records the mode and a mismatch
    # forces a rebuild in either direction.
    mode = ENV["SPIN_DEBUG"].to_s != "" ? "debug" : "release"
    stamp = File.join(bindir, ".#{exe}.mode")
    had = File.exist?(stamp) ? File.read(stamp).strip : "release"
    entry = File.join(prj.root, "bin/#{t}.rb")
    inputs_stamp = File.join(bindir, ".#{exe}.inputs")
    current = File.exist?(out) && extra == "" && had == mode
    if current && File.mtime(out).to_i > need && loaded_older?(inputs_stamp, out)
      puts "build #{t} (up to date)"
      next
    end
    # (read before the compile, so it names no file the compile did not see)
    inputs = build_inputs(prj, entry, out, extra)
    if current && built_from?(prj, out, inputs_stamp, inputs, native)
      puts "build #{t} (up to date)"
      next
    end
    puts "build #{t}"
    compile(prj, entry, out, extra)
    File.write(inputs_stamp, inputs)
    # (flags of one build make another kind of binary, which a plain build does
    # not reuse: --exceptions=abort links another runtime)
    File.write(stamp, extra == "" ? mode : mode + " " + extra)
  end
end

def cmd_run(prj, args)
  target = ""
  run_args = []
  seen_dd = false
  args.each do |a|
    if a == "--"
      seen_dd = true
    elsif seen_dd
      run_args.push(a)
    elsif target == ""
      target = a
    end
  end
  bins = prj.bins
  if target == ""
    spin_die("no executables in bin/") if bins.empty?
    spin_die("multiple executables (#{bins.join(', ')}): spin run <name>") if bins.length > 1
    target = bins[0]
  end
  cmd_build(prj, [target], "")
  cmd = sh_word(File.join(prj.root, "build/bin", target + EXEEXT))
  run_args.each { |a| cmd += " " + sh_word(a) }
  ok = system(cmd)
  exit(ok ? 0 : 1)
end

# --- test --------------------------------------------------------------------

# The exit status of a test that skips itself (automake's and Meson's).
SKIP_STATUS = 77

# The line `spin test` prints for a skipped test. One line of output is
# printed after the test name; more lines are printed below the skip line.
def skip_line(t, out)
  reason = out.chomp
  return "skip #{t}" if reason == ""
  return "skip #{t}\n#{reason}" if reason.include?("\n")
  "skip #{t}: #{reason}"
end

def cmd_test(prj, files, regen, extra)
  tests = prj.tests
  spin_die("no test/*.rb files") if tests.empty?
  tests = files.map { |f| File.basename(f) } unless files.empty?
  # A run with compiler flags after `--` builds into build/test-flags/ and
  # compiles each test on each run, as `spin build` does with them: the
  # binaries build/test/ reuses stay the default build's.
  tdir = File.join(prj.root, extra == "" ? "build/test" : "build/test-flags")
  Dir.mkdir(File.join(prj.root, "build")) unless Dir.exist?(File.join(prj.root, "build"))
  Dir.mkdir(tdir) unless Dir.exist?(tdir)
  inc = ""
  prj.dep_paths.each { |d| dependency_roots(d).each { |path| inc += " -I " + sh_word(path) } }
  inc += " -I " + sh_word(prj.root)
  tests.each do |t|
    spin_die("no such test: test/#{t}") unless File.exist?(File.join(prj.root, "test", t))
  end
  # regen rewrites each snapshot from CRuby; kept serial (it only runs ruby).
  # Both streams, merged: that is what a run is compared against below, and
  # what the no-snapshot path already captures from CRuby. Taking stdout alone
  # here wrote a snapshot the very next `spin test` could not match, for any
  # program that writes to stderr (#3405).
  if regen
    tests.each do |t|
      src = File.join(prj.root, "test", t)
      tmp = File.join(tdir, "#{t}.#{Process.pid}.regen")
      ran = system("ruby" + inc + " " + sh_word(src) + " > " + sh_word(tmp) + " 2>&1")
      spin_die("cannot capture the output of test/#{t}: #{tmp} was not written") unless File.exist?(tmp)
      out = File.read(tmp)
      File.delete(tmp)
      if !ran && $?.exitstatus == SKIP_STATUS
        puts skip_line(t, out)
        next
      end
      File.write(src + ".expected", out)
      puts "regen #{t}"
    end
    return
  end
  # Incremental-build freshness bound: a test binary newer than every project
  # input AND the compiler binary may be reused without recompiling (#3202).
  # Each test binary's bound is the project's inputs outside test/, the
  # files of test/ that are no test of their own (fixtures, subdirectories),
  # its own test file and the files it require_relative's: an edit to one
  # test no longer rebuilds every other.
  need = inputs_mtime(prj, tests: false)
  prj.seed_sigs.each do |p|
    m = File.mtime(p).to_i
    need = m if m > need
  end
  cm = File.exist?(spinel_bin) ? File.mtime(spinel_bin).to_i : 0
  need = cm if cm > need
  td = File.join(prj.root, "test")
  Dir.glob(File.join(td, "**", "*")).each do |f|
    next unless File.file?(f)
    next if File.dirname(f) == td && f.end_with?(".rb")
    m = File.mtime(f).to_i
    need = m if m > need
  end
  test_need = lambda do |t|
    src = File.join(td, t)
    n = need
    next n unless File.file?(src)
    m = File.mtime(src).to_i
    n = m if m > n
    File.read(src).scan(/require_relative\s*\(?\s*["']([^"']+)["']/).each do |(r)|
      dep = File.expand_path(r.end_with?(".rb") ? r : r + ".rb", td)
      next unless File.file?(dep)
      m = File.mtime(dep).to_i
      n = m if m > n
    end
    n
  end
  # Named in full: gcc on Windows writes `-o name` to name.exe, and File.exist?
  # does not look there for the shorter name.
  bins = tests.map { |t| File.join(tdir, t[0..-4] + EXEEXT) }
  # A binary newer than its freshness bound is still valid -- reuse it (marked
  # "(cached)") and skip the dominant recompile cost.
  cached = tests.map { |t| b = File.join(tdir, t[0..-4] + EXEEXT); extra == "" && File.exist?(b) && File.mtime(b).to_i > test_need.call(t) }
  # Phase 1: compile every stale test in PARALLEL. cc is the whole cost (the
  # spinel frontend is ~1ms) and the files are independent, so hand the compile
  # commands to `xargs -P` and let it saturate the cores -- ~ncores faster than
  # the old one-at-a-time build. Test binaries run once to check output, not for
  # speed, so compile at -O1 not the -O2 release default: -O1 still prunes the
  # unreferenced runtime-header statics (unlike -O0) while skipping the expensive
  # passes (~2x less cc per file). (#3202)
  # `nproc` is GNU coreutils; BSD/macOS answers via sysctl.
  nproc = `nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null`.to_i
  nproc = 1 if nproc < 1
  stale = 0
  cached.each { |c| stale += 1 unless c }
  # The compiler splits a generated unit of 4 MB or more and compiles its parts
  # at once, one a core as far as the memory goes (src/main.c, SPLIT_AUTO_BYTES). Inside
  # the slots xargs already fills, that nests: 4 large tests on 4 cores ran
  # 16 cc1 at once, each part re-reading the shared header and holding its
  # own few hundred MB, for no gain on cores that were already busy. When
  # the stale tests fill the slots, each compiles its C whole (--jobs=1): a
  # 24-test suite of a web framework (35 MB of preprocessed C per test) on 4
  # cores built in 969 s instead of 1188 s. Fewer stale tests than cores
  # leave the split to the compiler, as a single `spin test t.rb` does; a
  # --jobs after `--` is the caller's and stays.
  per_test = stale >= nproc && !extra.include?("--jobs") ? " --jobs=1" : ""
  cmds = []
  tests.each_index do |i|
    next if cached[i]
    # Drop the previous binary before compiling. A failed compile leaves it
    # where it was, and the run phase below reads File.exist? as "it built":
    # `spin test` printed the parse error, then ran the executable an OLDER
    # source had produced, compared ITS output against the snapshot, and
    # answered ok with exit 0 (#4085). What exists after this phase is now
    # what this phase produced.
    File.delete(bins[i]) if File.exist?(bins[i])
    cmds.push(compile_cmd(prj, File.join(prj.root, "test", tests[i]), bins[i], (extra == "" ? "-O 1" : "-O 1 " + extra) + per_test))
  end
  unless cmds.empty?
    # One script per compile command, and xargs hands each script's path
    # to sh: xargs -I caps the substituted command at 255 bytes, and only
    # FreeBSD's and macOS's take -S to raise it (OpenBSD's does not).
    # (the scripts carry this process's id: a second spin test in the
    # project writes and deletes its own)
    cf = File.join(tdir, ".compile-cmds")
    # (NUL-terminated paths: under -0 both GNU and BSD xargs take a path's
    # characters as written)
    scripts = []
    cmds.each_index do |k|
      sf = File.join(tdir, ".compile-#{Process.pid}-#{k}.sh")
      File.write(sf, cmds[k] + "\n")
      scripts.push(sf)
    end
    File.write(cf, scripts.join("\0") + "\0")
    system("xargs -0 -P #{nproc} -n 1 sh < " + sh_word(cf))
    cmds.each_index do |k|
      sf = File.join(tdir, ".compile-#{Process.pid}-#{k}.sh")
      File.delete(sf) if File.exist?(sf)
    end
    File.delete(cf) if File.exist?(cf)
  end
  # Phase 2: run each binary and compare, serial and in order (execution is
  # milliseconds; only the compile above was worth parallelizing).
  fails = 0
  skips = 0
  tests.each_index do |i|
    t = tests[i]
    bin = bins[i]
    unless File.exist?(bin)
      puts "FAIL #{t} (build failed)"
      fails += 1
      next
    end
    exp = File.join(prj.root, "test", t) + ".expected"
    outf = bin + ".out"
    ran = system(sh_word(bin) + " > " + sh_word(outf) + " 2>&1")
    how = ""
    unless ran
      st = $?.exitstatus
      how = st ? " (exit status #{st})" : " (signal #{$?.termsig})"
    end
    actual = File.exist?(outf) ? File.read(outf) : ""
    if !ran && $?.exitstatus == SKIP_STATUS
      puts skip_line(t, actual)
      skips += 1
      next
    end
    if File.exist?(exp)
      expected = File.read(exp)
    else
      # no snapshot: diff directly against CRuby (the subset-parity check)
      cexp = bin + ".cruby"
      system("ruby" + inc + " " + sh_word(File.join(prj.root, "test", t)) + " > " + sh_word(cexp) + " 2>&1")
      expected = File.exist?(cexp) ? File.read(cexp) : ""
    end
    if actual == expected && ran
      puts "ok   #{t}" + (cached[i] ? " (cached)" : "")
    else
      puts "FAIL #{t}#{how}"
      if actual != expected
        puts "--- expected"
        print expected
        puts "--- actual"
        print actual
      end
      fails += 1
    end
  end
  counted = tests.length - skips
  puts "#{counted - fails}/#{counted} passed" + (skips > 0 ? ", #{skips} skipped" : "")
  exit 1 if fails > 0
  counted - fails
end


# --- add / lock / fetch / vendor (M1) ------------------------------------------

def lock_from_records(prj)
  lines = []
  prj.dep_records.split("\n").each do |rec|
    next if rec == ""
    f = rec.split("\t")
    lines.push("\n[lock." + f[0] + "]\nversion = \"" + f[2] + "\"\n")
    if f[3] == "git" || f[3] == "index"
      us = f[4].split("\x01")
      sha = us.length > 1 ? us[1] : ""
      spin_die("cannot lock " + f[0] + ": its vendored copy has no .spin-sha to name a commit (run spin lock online)") if sha == ""
      lines.push("git = \"" + us[0] + "\"\nref = \"" + sha + "\"\n")
      # the manifest's ref the pin answers, "" for the default branch; split
      # drops a trailing empty field, so it is read defensively
      lines.push("requested = \"" + (us.length > 2 ? us[2] : "") + "\"\n") if f[3] == "git" && us.length < 4
    else
      lines.push("path = \"" + f[4] + "\"\n")
    end
  end
  write_lock(prj.root, lines)
  puts "locked " + prj.dep_paths.length.to_s + " package(s)"
end

def jq_str(s)
  out = ""
  s.split("").each do |ch|
    if ch == "\\" || ch == "\""
      out += "\\" + ch
    else
      out += ch
    end
  end
  "\"" + out + "\""
end

def cmd_list(prj, json)
  if json
    out = "["
    first = true
    prj.dep_records.split("\n").each do |rec|
      next if rec == ""
      f = rec.split("\t")
      src = f[3] == "path" ? f[4] : f[4].split("\x01")[0]
      out += "," unless first
      first = false
      out += "{\"name\":" + jq_str(f[0]) + ",\"version\":" + jq_str(f[2]) +
             ",\"kind\":" + jq_str(f[3]) + ",\"source\":" + jq_str(src) + "}"
    end
    puts out + "]"
  else
    prj.dep_records.split("\n").each do |rec|
      next if rec == ""
      f = rec.split("\t")
      src = f[3] == "path" ? f[4] : f[4].split("\x01")[0]
      puts f[0] + " " + f[2] + " (" + f[3] + " " + src + ")"
    end
  end
end

# name -> resolved dir, for walking each package's own manifest
def tree_children(dir)
  mf = File.join(dir, "spin.toml")
  return [] unless File.exist?(mf)
  TomlDoc.parse(File.read(mf)).table_keys("dependencies")
end

def tree_walk(prj, name, dir, version, indent, seen, json)
  out = ""
  if json
    out = "{\"name\":" + jq_str(name) + ",\"version\":" + jq_str(version) + ",\"deps\":["
  else
    puts indent + name + " " + version
  end
  first = true
  tree_children(dir).each do |dep|
    # resolved location/version from the flat record set
    ddir = ""
    dver = ""
    prj.dep_records.split("\n").each do |rec|
      f = rec.split("\t")
      if f[0] == dep
        ddir = f[1]
        dver = f[2]
      end
    end
    next if ddir == ""
    if seen.include?("|" + dep + "|")
      puts indent + "  " + dep + " " + dver + " (...)" unless json
      next
    end
    sub = tree_walk(prj, dep, ddir, dver, indent + "  ", seen + "|" + dep + "|", json)
    if json
      out += "," unless first
      first = false
      out += sub
    end
  end
  json ? out + "]}" : ""
end

def cmd_tree(prj, json)
  r = tree_walk(prj, prj.name, prj.root, gem_version_of(prj.root), "", "|" + prj.name + "|", json)
  puts r if json
end

def cmd_add(root, name, url, ref, pth, cons, feats)
  spin_die("usage: spin add <name> [--version C | --git URL [--ref R] | --path DIR] [--features A,B]") if name == ""
  mf = File.join(root, "spin.toml")
  text = File.read(mf)
  flist = ""
  feats.split(",").each do |ft|
    next if ft.strip == ""
    flist += ", " unless flist == ""
    flist += "\"" + ft.strip + "\""
  end
  fmember = flist == "" ? "" : ", features = [" + flist + "]"
  spec = ""
  if pth != ""
    spec = "{ path = \"" + pth + "\"" + fmember + " }"
  elsif url != ""
    spec = ref == "" ? "{ git = \"" + url + "\"" + fmember + " }"
                     : "{ git = \"" + url + "\", ref = \"" + ref + "\"" + fmember + " }"
  else
    # index form: bare name takes any release, --version narrows it; with
    # features the constraint moves inline as `version`
    index_refresh(false)
    c2 = cons == "" ? "*" : cons
    spec = flist == "" ? "\"" + c2 + "\""
                       : "{ version = \"" + c2 + "\"" + fmember + " }"
  end
  line = name + " = " + spec + "\n"
  if text.include?("\n[dependencies]\n")
    text = text.sub("\n[dependencies]\n", "\n[dependencies]\n" + line)
  elsif text.start_with?("[dependencies]\n")
    text = "[dependencies]\n" + line + text[15..-1]
  else
    text += "\n[dependencies]\n" + line
  end
  File.write(mf, text)
  prj = Project.new(root, true)
  lock_from_records(prj)
  puts "added " + name
end

def cmd_search(term)
  index_refresh(false)
  d = File.join(index_dir(false), "packages")
  found = 0
  Dir.glob(d + "/*.toml").sort.each do |gf|
    nm = File.basename(gf)[0..-6]
    next unless term == "" || nm.include?(term)
    gdoc = TomlDoc.parse(File.read(gf))
    best = ""
    i = 0
    while i < gdoc.array_len("release")
      v = gdoc.get(gdoc.array_table("release", i), "version")
      best = v if best == "" || vcmp(v, best) > 0
      i += 1
    end
    puts nm + " " + best + " " + gdoc.get("", "repo")
    found += 1
  end
  puts "no matches" if found == 0
end

def cmd_remove(root, name)
  mf = File.join(root, "spin.toml")
  out = ""
  File.read(mf).split("\n").each do |l|
    out += l + "\n" unless l.strip.start_with?(name + " ") || l.strip.start_with?(name + "=")
  end
  File.write(mf, out)
  prj = Project.new(root, true)
  lock_from_records(prj)
  puts "removed " + name
end

# --- publish (index PR automation) --------------------------------------------
# `spin publish` folds "get my release into the index" into one command:
# validate identity + a pushed, version-consistent commit, run the tests as a
# hard gate (R8), write packages/<name>.toml, then submit -- straight push with
# --direct (index write access), a gh-driven fork + PR when gh is available,
# or printed instructions otherwise. No tarballs, no accounts: the git
# identity is the identity, and nothing executes at fetch time.

def publish_repo_url(root, override)
  u = override
  u = sh_read("git -C " + sh_word(root) + " remote get-url origin") if u == ""
  spin_die("publish: no git remote (set one or pass --repo URL)") if u == ""
  # normalize the GitHub ssh form; consumers clone anonymously
  if u.start_with?("git@github.com:")
    u = "https://github.com/" + u[15..-1].to_s
  end
  u = u[0..-5] if u.end_with?(".git")
  spin_die("publish: " + u + " is not fetchable by others (file:// and local paths cannot be published)") if u.start_with?("file://") || u.start_with?("/") || u.start_with?(".")
  u
end

# `spin install`: build this package's executables and copy them onto PATH --
# the last step of "I wrote a CLI and now I use it". Local sources only;
# installing a tool from the index is a separate (deferred) verb, so the
# rubygems reading of `install <name>` never collides with bin/<name>.
def install_dir(prefix)
  return prefix if prefix != ""
  d = ENV["XDG_BIN_HOME"].to_s
  # (a leading "~/" the shell expanded where the variable had it literally)
  return d.start_with?("~/") ? ENV["HOME"].to_s + d[1..-1].to_s : d if d != ""
  File.join(ENV["HOME"].to_s, ".local/bin")
end

def cmd_install(prj, targets, prefix, uninstall)
  bins = prj.bins
  spin_die("no bin/*.rb executables (a library has nothing to install)") if bins.empty?
  targets = bins if targets.empty?
  targets.each { |t| spin_die("no such executable: bin/#{t}.rb") unless bins.include?(t) }
  d = install_dir(prefix)
  if uninstall
    targets.each do |t|
      f = File.join(d, t + EXEEXT)
      if File.exist?(f)
        File.delete(f)
        puts "uninstalled " + f
      else
        puts "not installed: " + f
      end
    end
    return
  end
  cmd_build(prj, targets, "")
  system("mkdir -p " + sh_word(d))
  targets.each do |t|
    src = File.join(prj.root, "build/bin", t + EXEEXT)
    dst = File.join(d, t + EXEEXT)
    spin_die("install: copy failed for " + t) unless system("install -m 755 " + sh_word(src) + " " + sh_word(dst))
    puts "installed " + t + " -> " + dst
  end
end

def cmd_publish(root, repo_override, ref_override, direct)
  toml = TomlDoc.parse(File.read(File.join(root, "spin.toml")))
  name = toml.get("package", "name")
  version = toml.get("package", "version")
  spin_die("publish makes identity mandatory: set [package] name and version in spin.toml") if name == "" || version == ""
  repo = publish_repo_url(root, repo_override)

  dirty = sh_read("git -C " + sh_word(root) + " status --porcelain")
  spin_die("publish: uncommitted changes (commit and push first)") if dirty != "" && ref_override == ""
  ref = ref_override == "" ? sh_read("git -C " + sh_word(root) + " rev-parse HEAD") : ref_override
  spin_die("publish: cannot resolve HEAD (is this a git repo?)") if ref == ""
  spin_die("publish: a commit cannot begin with \"-\"") if ref.start_with?("-")

  # the commit must be reachable by consumers: some remote branch contains it
  reach = sh_read("git -C " + sh_word(root) + " branch -r --contains " + sh_word(ref))
  spin_die("publish: commit " + ref[0..11].to_s + " is not on any remote branch (git push first)") if reach == ""

  # the tree at the release ref must carry the version being published
  tv = ""
  sh_read("git -C " + sh_word(root) + " show " + sh_word(ref + ":spin.toml")).split("\n").each do |l|
    tv = TomlDoc.parse(l + "\n").get("", "version") if l.strip.start_with?("version")
  end
  spin_die("publish: spin.toml at " + ref[0..11].to_s + " says version \"" + tv + "\", manifest says \"" + version + "\"") if tv != version

  # hard test gate (R8): a package publishes with passing tests or not at all
  prj = Project.new(root)
  spin_die("publish requires tests: add test/*.rb (spin test)") if prj.tests.empty?
  passed = cmd_test(prj, [], false, "")   # exits non-zero on any failure
  # A run in which every test skips returns normally; a gate needs a pass.
  spin_die("every test skipped: spin publish needs at least one passing test") if passed == 0

  # write the index entry
  index_refresh(false)
  idir = index_dir(false)
  gf = File.join(idir, "packages", name + ".toml")
  entry = ""
  if File.exist?(gf)
    gdoc = TomlDoc.parse(File.read(gf))
    erepo = gdoc.get("", "repo")
    spin_die("publish: index name \"" + name + "\" belongs to " + erepo + " (same name means the same library; rename per the name policy)") if erepo != repo
    i = 0
    while i < gdoc.array_len("release")
      # Compare the way the SOLVER does, not textually. vcmp pads the shorter
      # side with zeros and reads each field as a number, so "1.2" and "1.2.0"
      # -- and "2026.9.8" and "2026.09.08" -- are ONE version to every
      # constraint, while a string compare lets both into the index. The
      # duplicate then also splits the native object cache, whose directory
      # name is the version as written.
      ev = gdoc.get(gdoc.array_table("release", i), "version")
      spin_die("publish: " + name + " " + version + " is already in the index" +
               (ev == version ? "" : " (as \"" + ev + "\", which is the same version)")) if vcmp(ev, version) == 0
      i += 1
    end
    entry = File.read(gf)
  else
    entry = "name = \"" + name + "\"\nrepo = \"" + repo + "\"\n"
  end
  entry += "\n[[release]]\nversion = \"" + version + "\"\nref = \"" + ref + "\"\n"
  rev = spinel_rev
  if rev != ""
    entry += "\n[[probe]]\nversion = \"" + version + "\"\nspinel = \"" + rev + "\"\nresult = \"pass\"\ndate = \"" + Time.now.strftime("%Y-%m-%d") + "\"\n"
  end

  if direct
    File.write(gf, entry)
    ok = system("git -C " + sh_word(idir) + " add " + sh_word("packages/" + name + ".toml")) &&
         system("git -C " + sh_word(idir) + " -c user.email=spin@publish -c user.name=spin commit -qm " + sh_word(name + " " + version)) &&
         system("git -C " + sh_word(idir) + " push -q origin HEAD")
    spin_die("publish --direct: push to the index failed (no write access?)") unless ok
    puts "published " + name + " " + version + " (direct)"
    return
  end

  if system("gh --version > /dev/null 2>&1")
    # work in a scratch clone so the cache index stays on main
    tmp = File.join(File.dirname(idir), ".publish-" + name)
    system("rm -rf " + sh_word(tmp))
    spin_die("publish: cannot clone the index") unless system("git clone -q -- " + sh_word(idir) + " " + sh_word(tmp))
    File.write(File.join(tmp, "packages", name + ".toml"), entry)
    br = "publish-" + name + "-" + version.gsub(".", "-")
    login = sh_read("gh api user -q .login")
    spin_die("publish: gh is installed but not authenticated (gh auth login)") if login == ""
    system("gh repo fork " + sh_word(spin_index_url) + " --clone=false > /dev/null 2>&1")
    ok = system("git -C " + sh_word(tmp) + " checkout -qb " + sh_word(br)) &&
         system("git -C " + sh_word(tmp) + " add " + sh_word("packages/" + name + ".toml")) &&
         system("git -C " + sh_word(tmp) + " -c user.email=spin@publish -c user.name=spin commit -qm " + sh_word(name + " " + version)) &&
         system("git -C " + sh_word(tmp) + " push -q " + sh_word("https://github.com/" + login + "/spin-index.git") + " " + sh_word(br + ":" + br))
    spin_die("publish: pushing the fork branch failed") unless ok
    body = "spin publish: " + name + " " + version + "%0A%0Arepo: " + repo + "%0Aref: " + ref + "%0Atests: pass (spin test gate)"
    body = body.gsub("%0A", "\n")
    okpr = system("gh pr create --repo " + sh_word(spin_index_url.sub("https://github.com/", "")) +
                  " --head " + sh_word(login + ":" + br) +
                  " --title " + sh_word(name + " " + version) +
                  " --body " + sh_word(body))
    system("rm -rf " + sh_word(tmp))
    spin_die("publish: gh pr create failed") unless okpr
    puts "published " + name + " " + version + " (PR opened)"
    return
  end

  puts "gh not found -- open a pull request against " + spin_index_url
  puts "adding this as packages/" + name + ".toml:"
  puts ""
  puts entry
end

# Remove a copy spin made. A package may hold read-only folders, which rm
# cannot empty, so they are made writable first (find follows no link).
def remove_copy(path)
  return unless File.exist?(path) || File.symlink?(path)
  system("find " + sh_word(path) + " -type d -exec chmod u+w {} +") unless File.symlink?(path)
  spin_die("cannot remove " + path) unless system("rm -rf " + sh_word(path))
end

def make_dir(dir)
  Dir.mkdir(dir) unless Dir.exist?(dir)
rescue StandardError => e
  spin_die("cannot create " + dir + ": " + e.message)
end

def rename_copy(from, to)
  File.rename(from, to)
rescue StandardError => e
  spin_die("cannot rename " + from + " to " + to + ": " + e.message)
end

# Put the new copy `tmp` in the place of `dst`, which is set aside as `old`.
# Another spin command takes the gap between the renames for a stopped run
# and puts `old` back, so the swap is tried again.
def swap_copy(tmp, dst, old)
  tries = 0
  loop do
    if File.exist?(dst) || File.symlink?(dst)
      remove_copy(old)
      rename_copy(dst, old)
    end
    begin
      File.rename(tmp, dst)
      break
    rescue StandardError => e
      tries += 1
      spin_die("cannot rename " + tmp + " to " + dst + ": " + e.message) unless tries < 3 && File.directory?(dst)
    end
  end
  remove_copy(old)
end

# Copy a source to `to`, which does not exist. A source that holds the project
# (a library with examples/ that depend on it) holds vendor/packages too, where
# the copy goes: its other entries are copied one by one, without that folder.
def copy_source(from, to, vg)
  src = File.realpath(from)
  out = File.realpath(vg)
  return system("cp -a " + sh_word(src) + " " + sh_word(to)) unless out.start_with?(src + "/")
  way = out[(src.length + 1)..-1].to_s.split("/")
  made = []
  way.each_with_index do |step, i|
    Dir.mkdir(to)
    made.push(src + "\t" + to)
    Dir.children(src).each do |e|
      next if e == step
      return false unless system("cp -a " + sh_word(File.join(src, e)) + " " + sh_word(File.join(to, e)))
    end
    break if i == way.length - 1
    src = File.join(src, step)
    to = File.join(to, step)
  end
  # the modes last: a read-only folder takes no more entries
  made.reverse.each do |pair|
    a, b = pair.split("\t")
    File.chmod(File.stat(a).mode & 07777, b)
  end
  true
end

def cmd_vendor(prj)
  vg = File.join(prj.root, "vendor")
  make_dir(vg)
  vg = File.join(vg, "packages")
  make_dir(vg)
  prj.dep_records.split("\n").each do |rec|
    next if rec == ""
    f = rec.split("\t")
    dst = File.join(vg, f[0] + "-" + f[2])
    # Offline the source can be dst itself. The copy is made first and swapped
    # in, under names that no search for a copy matches, so a whole one is
    # there whenever a run stops.
    tmp = File.join(vg, "." + f[0] + "-" + f[2] + ".new")
    old = File.join(vg, "." + f[0] + "-" + f[2] + ".old")
    # an empty path folder is not vendored: its copy, if there is one, stays
    if f[3] == "path" && Dir.children(f[1]).empty?
      used = prj.vendored_dir(prj.root, f)
      kept = used != f[1] && !Dir.children(used).empty?
      $stderr.puts "spin: warning: " + f[1] + " is empty; " + (kept ? "keeping vendor/packages/" + File.basename(used) : "not vendoring " + f[0])
      next
    end
    remove_copy(tmp)
    # with no copy in place, `old` is the last whole one and could not be put back
    if (File.exist?(old) || File.symlink?(old)) && !File.exist?(dst)
      spin_die("cannot vendor " + f[0] + ": " + old + " is the only copy left; rename it to " + dst)
    end
    remove_copy(old)
    begin
      copied = copy_source(f[1], tmp, vg)
    rescue StandardError => e
      remove_copy(tmp)
      spin_die("cannot vendor " + f[0] + ": " + e.message)
    end
    unless copied
      remove_copy(tmp)
      spin_die("cannot vendor " + f[0] + ": copying " + f[1] + " failed")
    end
    swap_copy(tmp, dst, old)
    puts "vendored " + f[0] + "-" + f[2]
  end
end

# --- scaffold ----------------------------------------------------------------

APP_MANIFEST = <<TOML
# spin manifest -- an application needs no [package] identity.
# Add dependencies like:
#   [dependencies]
#   ansi = { path = "../spinel-ansi" }
TOML


# ---- spin ext: compile a Ruby kernel into a CRuby extension ---------------
# (docs/internals/ext-design.md M2.) `new` scaffolds a gem whose source is
# plain Ruby (the fallback and the oracle), `build` emits the kernel, shim
# and header via `spinel --ext cruby` and vendors the runtime sources flat
# into ext/, `test` compiles the extension and runs the differential
# harness -- every case through the pure kernel AND the .so.

def ext_camel(name)
  out = ""
  name.split("_").each { |w| out += w.length > 0 ? w[0, 1].upcase + w[1, w.length] : "" }
  out
end

# [ext] module + entries from spin.toml; dies with usage when absent.
def ext_manifest(root)
  toml = TomlDoc.parse(File.read(File.join(root, "spin.toml")))
  mod = toml.get("ext", "module")
  entries = toml.get_array("ext", "entries")
  spin_die("spin.toml has no [ext] section (module = \"...\", entries = [\"Mod.m\"])") if mod == "" || entries == ""
  [mod, entries]
end

# The spinel installation's runtime sources (bin/spinel -> ../lib).
def ext_runtime_dir
  rt = spinel_hdr_dir
  if rt == "" || Dir.glob(File.join(rt, "*.c")).empty?
    spin_die("spin ext build: can't find the Spinel runtime sources; set SPINEL_HDR_DIR to the runtime's lib directory")
  end
  rt
end

def cmd_ext_new(name)
  spin_die("usage: spin ext new <name>") if name == ""
  spin_die("#{name}: already exists") if File.exist?(name)
  mod = ext_camel(name)
  Dir.mkdir(name)
  Dir.mkdir(File.join(name, "lib"))
  Dir.mkdir(File.join(name, "lib", name))
  Dir.mkdir(File.join(name, "ext"))
  Dir.mkdir(File.join(name, "ext", name))
  Dir.mkdir(File.join(name, "test"))
  File.write(File.join(name, "spin.toml"), <<TOML)
[package]
name = "#{name}"
version = "0.1.0"

[ext]
module = "#{mod}"
entries = ["#{mod}.double"]
TOML
  File.write(File.join(name, "lib", "#{name}.rb"), <<RB)
# #{name}: loads the compiled extension, or the same code as plain Ruby.
begin
  require "#{name}/#{name}"
rescue LoadError
  require "#{name}/kernel"
end
RB
  File.write(File.join(name, "lib", name, "kernel.rb"), <<RB)
# The kernel: plain Ruby. Runs under CRuby unchanged (the fallback and the
# test oracle); `spin ext build` compiles it into the extension. The guarded
# block below is the manual test driver AND the entry methods' call-site
# type source -- it never runs at extension load.
module #{mod}
  def self.double(n)
    n * 2
  end
end

if __FILE__ == $0
  p #{mod}.double(21)
end
RB
  File.write(File.join(name, "ext", name, "extconf.rb"), <<RB)
require "mkmf"
$INCFLAGS << " -I$(srcdir)"
# What spinel compiles its own output with: every NULL test kept, and with gcc 11
# and 12 no dead code elimination of trees (it drops a call there)
append_cflags("-fno-delete-null-pointer-checks")
macros = `echo | \#{RbConfig::CONFIG["CC"]} -dM -E - 2>/dev/null`
gnuc = macros[/^#define __GNUC__ (\\d+)/, 1].to_i
append_cflags(["-fno-tree-sra", "-fno-tree-dce"]) if !macros.include?("__clang__") && (gnuc == 11 || gnuc == 12)
create_makefile("#{name}/#{name}")
RB
  File.write(File.join(name, "test", "differential.rb"), <<RB)
# Every case runs through the pure-Ruby kernel AND the compiled extension,
# and the answers must match -- the kernel is its own oracle. Run via
# `spin ext test`; add cases as [:method, [args...]].
so_dir = ENV["SPIN_EXT_SO_DIR"].to_s
raise "run this via `spin ext test`" if so_dir.empty?
$LOAD_PATH.unshift(so_dir)
# The compiled extension itself, not the loader: the loader falls back to the
# kernel, and the kernel against itself always matches.
require "#{name}/#{name}"

pure = Module.new
src = File.read(File.expand_path("../lib/#{name}/kernel.rb", __dir__))
pure.module_eval(src.sub(/^if __FILE__.*\z/m, ""))
PURE = pure::#{mod}

CASES = [
  [:double, [21]],
  [:double, [0]],
  [:double, [-7]],
]

fails = 0
CASES.each do |m, args|
  want = PURE.public_send(m, *args)
  got = #{mod}.public_send(m, *args)
  next if want == got
  fails += 1
  puts "DIFF \#{m}(\#{args.map(&:inspect).join(", ")}): pure=\#{want.inspect} ext=\#{got.inspect}"
end
puts fails.zero? ? "differential: \#{CASES.length}/\#{CASES.length} match" : "differential: \#{fails} case(s) diverge"
exit(fails.zero? ? 0 : 1)
RB
  author = sh_read("git config user.name").strip
  author = "unknown" if author == ""
  File.write(File.join(name, "#{name}.gemspec"), <<RB)
Gem::Specification.new do |s|
  s.name = "#{name}"
  s.version = "0.1.0"
  s.summary = "#{name}: a Ruby kernel compiled to a native extension by Spinel"
  s.authors = ["#{author}"]
  s.files = Dir["lib/**/*.rb", "ext/**/*.{c,h,rb}"]
  s.extensions = ["ext/#{name}/extconf.rb"]
  s.required_ruby_version = ">= 3.0"
end
RB
  File.write(File.join(name, ".gitignore"), "/build/\n/ext/#{name}/*.o\n/ext/#{name}/Makefile\n")
  system("git -C " + sh_word(name) + " init -q")
  puts "created #{name}/ (extension gem; edit lib/#{name}/kernel.rb, then `spin ext build`)"
end

def cmd_ext_build(root)
  pkg = TomlDoc.parse(File.read(File.join(root, "spin.toml"))).get("package", "name")
  spin_die("spin.toml has no [package] name") if pkg == ""
  parts = ext_manifest(root)
  entries = parts[1].split("\n").join(",")
  extdir = File.join(root, "ext", pkg)
  kernel = File.join(root, "lib", pkg, "kernel.rb")
  spin_die("#{kernel}: not found") unless File.exist?(kernel)
  Dir.mkdir(extdir) unless File.exist?(extdir)
  cmd = sh_word(spinel_bin) + " " + sh_word(kernel) + " -c --no-line-map --ext cruby" +
        " --ext-init " + sh_word("spx_init_" + pkg) +
        " --ext-entry " + sh_word(entries) +
        " -o " + sh_word(File.join(extdir, pkg + ".c"))
  spin_die("spin ext build: spinel failed") unless run_command(cmd)
  # vendor the runtime sources flat beside the generated C (basenames are
  # unique across lib/ and lib/regexp/); the gem then builds with cc alone.
  rt = ext_runtime_dir
  n = 0
  (Dir.glob(File.join(rt, "*.c")) + Dir.glob(File.join(rt, "*.h")) + Dir.glob(File.join(rt, "*.inc")) +
   Dir.glob(File.join(rt, "regexp", "*.c")) + Dir.glob(File.join(rt, "regexp", "*.h")) +
   Dir.glob(File.join(rt, "regexp", "*.inc")) + Dir.glob(File.join(rt, "regexp", "shim", "*.h"))).each do |f|
    File.write(File.join(extdir, File.basename(f)), File.read(f))
    n += 1
  end
  # <mruby/string.h> and its siblings keep their directory: the vendored
  # regexp engine names them by that path
  mdir = File.join(extdir, "mruby")
  Dir.mkdir(mdir) unless File.exist?(mdir)
  Dir.glob(File.join(rt, "regexp", "shim", "mruby", "*.h")).each do |f|
    File.write(File.join(mdir, File.basename(f)), File.read(f))
    n += 1
  end
  unless File.exist?(File.join(extdir, "spinel_rt.h")) && File.exist?(File.join(extdir, "sp_gc.c"))
    spin_die("spin ext build: no runtime sources in #{rt}")
  end
  puts "built ext/#{pkg}/ (#{pkg}.c, #{pkg}.h, #{pkg}_ext.c + #{n} runtime files)"
end

# " -fno-tree-sra -fno-tree-dce" for gcc 11 and 12, whose dead code elimination drops
# the condition of a call in spinel's C (src/main.c cc_dce_loses_calls, common.mk CC_DCE_FLAGS)
def cc_dce_flags(cc)
  macros = sh_read("echo | " + cc + " -dM -E -")
  return "" if macros.include?("__clang__")
  m = macros.match(/#define __GNUC__ (\d+)/)
  m && (m[1] == "11" || m[1] == "12") ? " -fno-tree-sra -fno-tree-dce" : ""
end

def cmd_ext_test(root)
  pkg = TomlDoc.parse(File.read(File.join(root, "spin.toml"))).get("package", "name")
  extdir = File.join(root, "ext", pkg)
  spin_die("run `spin ext build` first") unless File.exist?(File.join(extdir, pkg + "_ext.c"))
  rh = sh_read("ruby -e 'puts RbConfig::CONFIG[\"rubyhdrdir\"]'").strip
  ra = sh_read("ruby -e 'puts RbConfig::CONFIG[\"rubyarchhdrdir\"]'").strip
  dlext = sh_read("ruby -e 'puts RbConfig::CONFIG[\"DLEXT\"]'").strip
  spin_die("spin ext test: needs the ruby development headers (ruby.h)") if rh == "" || !File.exist?(File.join(rh, "ruby.h"))
  so_dir = File.join(root, "build", "ext")
  Dir.mkdir(File.join(root, "build")) unless File.exist?(File.join(root, "build"))
  Dir.mkdir(so_dir) unless File.exist?(so_dir)
  pkg_dir = File.join(so_dir, pkg)
  Dir.mkdir(pkg_dir) unless File.exist?(pkg_dir)
  soflags = sh_read("uname -s").strip == "Darwin" ? "-bundle -Wl,-undefined,dynamic_lookup" : "-shared"
  cc = ENV["CC"].to_s == "" ? "cc" : ENV["CC"]
  cmd = cc + " " + soflags + " -fPIC -O2 -Wno-all -fno-delete-null-pointer-checks" + cc_dce_flags(cc) +
        " -I" + sh_word(rh) + " -I" + sh_word(ra) + " -I" + sh_word(extdir) +
        " " + Dir.glob(File.join(extdir, "*.c")).map { |c| sh_word(c) }.join(" ") +
        " -lm -o " + sh_word(File.join(pkg_dir, pkg + "." + dlext))
  spin_die("spin ext test: extension did not compile") unless run_command(cmd)
  # The .so sits where extconf.rb installs it (<pkg>/<pkg>), so the loader in
  # lib/ requires it as it would from the installed gem.
  ok = system("SPIN_EXT_SO_DIR=" + sh_word(so_dir) + " ruby -I " + sh_word(File.join(root, "lib")) +
              " " + sh_word(File.join(root, "test", "differential.rb")))
  spin_die("spin ext test: differential failed") unless ok
end

def cmd_new(name, lib)
  spin_die("usage: spin new <name> [--lib]") if name == ""
  spin_die("#{name}: already exists") if File.exist?(name)
  Dir.mkdir(name)
  Dir.mkdir(File.join(name, "test"))
  if lib
    File.write(File.join(name, "spin.toml"),
               "[package]\nname = \"#{name}\"\nversion = \"0.1.0\"\n\n# published repos are conventionally named spinel-#{name}\n")
    File.write(File.join(name, "#{name}.rb"), "# #{name}: library entry (require \"#{name}\")\n")
  else
    File.write(File.join(name, "spin.toml"), APP_MANIFEST)
    Dir.mkdir(File.join(name, "bin"))
    File.write(File.join(name, "bin/#{name}.rb"), "puts \"Hello from #{name}\"\n")
  end
  File.write(File.join(name, ".gitignore"), "/build/\n")
  system("git -C " + sh_word(name) + " init -q")
  puts "created #{name}/#{lib ? " (library)" : ""}"
end

def cmd_init
  spin_die("spin.toml already exists") if File.exist?("spin.toml")
  File.write("spin.toml", APP_MANIFEST)
  puts "wrote spin.toml"
end

# --- main --------------------------------------------------------------------

# --verbose belongs to spin and only to spin: strip it from the part of
# ARGV before the `--` separator, leaving any --verbose after `--` in
# `rest` so it reaches the program (e.g. `spin run app -- --verbose`
# forwards --verbose to the app, not to spin).
dd = ARGV.index("--")
spin_part = dd ? ARGV[0, dd] : ARGV
app_part = dd ? ARGV[(dd + 1)..] : []
$spin_verbose = spin_part.count("--verbose") > 0 || ENV["SPIN_VERBOSE"].to_s != ""
args = spin_part.reject { |a| a == "--verbose" } + (dd ? ["--"] : []) + app_part
cmd = args.empty? ? "" : args[0]
rest = args[1..] || []
# `spin <command> --help` answers with the usage and runs nothing: a command
# like pack or build starts work at once otherwise, which is not what someone
# asking for help wanted (#4507). Only the part before `--` is spin's.
if (rest.index("--") ? rest[0, rest.index("--")] : rest).any? { |a| a == "--help" || a == "-h" }
  puts SPIN_USAGE
  exit 0
end

case cmd
when "new"
  lib = rest.include?("--lib")
  names = rest.reject { |a| a.start_with?("--") }
  cmd_new(names.empty? ? "" : names[0], lib)
when "init"
  cmd_init
when "add"
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found") if root == ""
  nm = ""
  url = ""
  ref = ""
  pth = ""
  cons = ""
  feats = ""
  i2 = 0
  while i2 < rest.length
    a = rest[i2]
    if a == "--git"
      i2 += 1
      url = rest[i2].to_s
    elsif a == "--ref"
      i2 += 1
      ref = rest[i2].to_s
    elsif a == "--path"
      i2 += 1
      pth = rest[i2].to_s
    elsif a == "--version"
      i2 += 1
      cons = rest[i2].to_s
    elsif a == "--features"
      i2 += 1
      feats = rest[i2].to_s
    elsif !a.start_with?("--") && nm == ""
      nm = a
    end
    i2 += 1
  end
  cmd_add(root, nm, url, ref, pth, cons, feats)
when "remove"
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found") if root == ""
  cmd_remove(root, rest.empty? ? "" : rest[0])
when "lock", "fetch", "vendor"
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found") if root == ""
  prj = Project.new(root, cmd == "lock")
  lock_from_records(prj) if cmd == "lock"
  puts "fetched " + prj.dep_paths.length.to_s + " package(s)" if cmd == "fetch"
  cmd_vendor(prj) if cmd == "vendor"
when "ext"
  sub = rest.empty? ? "" : rest[0]
  if sub == "new"
    cmd_ext_new(rest.length > 1 ? rest[1] : "")
  elsif sub == "build" || sub == "test"
    root = find_root(Dir.pwd)
    spin_die("no spin.toml found") if root == ""
    cmd_ext_build(root) if sub == "build"
    cmd_ext_test(root) if sub == "test"
  else
    spin_die("usage: spin ext new <name> | spin ext build | spin ext test")
  end
when "flags"
  # The handoff: spin resolves the dependencies and warms the native cache,
  # then hands the compiler flags to whoever is driving the build. An
  # application whose repository spin does not own -- Ruby and C side by side
  # under one Makefile -- keeps its layout and still consumes packages (#4105).
  #
  # `--deps` prints the toolchain files that build instead of the flags, for a
  # Makefile to list as prerequisites. Without them a rule whose prerequisites
  # are the .rb sources answers "up to date" after the compiler or its runtime
  # changed, and the next thing you run is a binary built by the old one -- an
  # A/B measurement compared two builds of the same compiler that way, and the
  # only tell was that a flag it had armed produced no output (#4386). The
  # runtime archives are listed as well as the compiler: a change under lib/
  # rebuilds them and leaves bin/spinel untouched.
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found") if root == ""
  # it runs the dependencies' native build steps when the cache is cold, so it takes the
  # same one-run consent as build
  ENV["SPIN_ALLOW_NATIVE_BUILD"] = "1" if rest.include?("--allow-native-build")
  if rest.include?("--deps")
    puts toolchain_deps.join(" ")
  else
    puts Project.new(root).printed_flags
  end
when "pack"
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found") if root == ""
  outdir = ""
  tg = []
  i = 0
  while i < rest.length
    if rest[i] == "--out"
      outdir = i + 1 < rest.length ? File.expand_path(rest[i + 1]) : ""
      i += 1
    else
      tg << rest[i]
    end
    i += 1
  end
  cmd_pack(Project.new(root), tg, outdir)
when "search"
  cmd_search(rest.empty? ? "" : rest[0])
when "install"
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found") if root == ""
  prj = Project.new(root)
  pfx = ""
  names = []
  i4 = 0
  while i4 < rest.length
    a4 = rest[i4]
    if a4 == "--prefix"
      i4 += 1
      pfx = rest[i4].to_s
    elsif !a4.start_with?("--")
      names.push(a4)
    end
    i4 += 1
  end
  cmd_install(prj, names, pfx, rest.include?("--uninstall"))
when "publish"
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found") if root == ""
  rp = ""
  rf = ""
  i3 = 0
  while i3 < rest.length
    a3 = rest[i3]
    if a3 == "--repo"
      i3 += 1
      rp = rest[i3].to_s
    elsif a3 == "--ref"
      i3 += 1
      rf = rest[i3].to_s
    end
    i3 += 1
  end
  cmd_publish(root, rp, rf, rest.include?("--direct"))
when "list", "tree"
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found") if root == ""
  prj = Project.new(root)
  json = rest.include?("--json")
  cmd_list(prj, json) if cmd == "list"
  cmd_tree(prj, json) if cmd == "tree"
when "trust"
  spin_die("usage: spin trust <name>") if rest.empty?
  native_trust!(rest[0])
  puts "trusted: #{rest[0]} (native build steps run without prompting)"
when "build", "run", "test", "clean"
  root = find_root(Dir.pwd)
  spin_die("no spin.toml found (run `spin init`, or `spin new <name>`)") if root == ""
  if rest.include?("--allow-native-build")
    ENV["SPIN_ALLOW_NATIVE_BUILD"] = "1"
    rest = rest.reject { |a| a == "--allow-native-build" }
  end
  # Only args BEFORE a `--` are spin's; everything after belongs to the target
  # program. `-g` is a plausible flag for a program to want, and `spin run app
  # -- -g` must pass it through rather than turn into a debug build.
  dd = rest.index("--")
  spin_args = dd ? rest[0, dd] : rest
  if spin_args.include?("--debug") || spin_args.include?("-g")
    ENV["SPIN_DEBUG"] = "1"
    tail = dd ? rest[dd..] : []
    rest = spin_args.reject { |a| a == "--debug" || a == "-g" } + tail
  end
  prj = Project.new(root)
  case cmd
  when "build"
    extra = ""
    if rest.include?("--")
      di = rest.index("--").to_i
      refuse_emit_only(rest[(di + 1)..-1], "build", "build/bin/")
      extra = compiler_words(rest[(di + 1)..-1])
      # `rest[0, di]`, not `rest[0..(di - 1)]`: with `--` first (`spin build --
      # --profile`, no target named) di is 0 and `rest[0..-1]` is the WHOLE
      # array, so `--` survives as a build target and the run dies with
      # "no such executable: bin/--.rb" instead of building every bin with the
      # extra flag.
      rest = rest[0, di]
    end
    cmd_build(prj, rest, extra)
  when "run"
    cmd_run(prj, rest)
  when "test"
    # as for build: the words after `--` are compiler flags
    extra = ""
    if rest.include?("--")
      di = rest.index("--").to_i
      refuse_emit_only(rest[(di + 1)..-1], "test", "build/test-flags/")
      extra = compiler_words(rest[(di + 1)..-1])
      rest = rest[0, di]
    end
    regen = rest.include?("--regen")
    files = rest.reject { |a| a.start_with?("--") }
    cmd_test(prj, files, regen, extra)
  when "clean"
    run_command("rm -rf " + sh_word(File.join(prj.root, "build")))
    puts "cleaned"
  end
when "--version"
  # spin and spinel ship together and normally carry one stamp, so one line
  # in spinel's shape, with the C compiler the driven spinel reports:
  #   spin 2026.09.12 (112bae85) [gcc 13.3.0 (cc)]
  # The spinel spin drives is the sibling binary when spin is installed
  # beside one and otherwise the one on PATH, so it CAN be another build;
  # only then is it named, on a second line.
  mine = "spin #{SPIN_RELEASE} (#{SPIN_BUILD_REV})"
  sv = sh_read(sh_word(spinel_bin) + " --version").strip
  f = sv.split(" ")
  same = f.length >= 3 && f[1] == SPIN_RELEASE && f[2] == "(#{SPIN_BUILD_REV})"
  cc = sv.index("[") ? sv[sv.index("[")..-1] : ""
  if same
    puts cc == "" ? mine : mine + " " + cc
  else
    puts mine
    puts "driving " + sv if sv != ""
  end
else
  puts SPIN_USAGE
  exit(cmd == "" || cmd == "help" || cmd == "--help" ? 0 : 3)
end
