#!/bin/sh
# Each require (#9898) is a LoadNode carrying the
# file it loads: the one its own call resolved to, also where flatten meets
# a file's requires in another order than its tree has them (a begin's
# ensure before its else) and when two are on one line. The libraries
# CRuby has at boot are LoadNodes ahead of the entry's statements, in the
# order they load.
#
# Each required file's top level runs at its require, once, with locals of
# its own: every test/load_graph program with an .expected prints what
# CRuby prints and exits as CRuby does, 0 unless a `# spinel: exit N` line
# in its first lines gives N (the others are the files they require).
# A require that names no file raises LoadError when it runs (and says so
# when it compiles, unless a rescue its begin runs catches it), and a
# --debug build reports a required file's frames as CRuby does
# (`<top (required)>`, `Kernel#require_relative`). What graph mode does not
# compile yet it refuses by name: a load of the entry file. An autoload
# at file level loads its file before the first statement after it that
# reaches its constant (the others where they run); a call the trees do not
# settle between the
# program's own autoload and the builtin is refused by name.
# A required file that only defines things costs no C. A require whose path is computed when it
# runs names a set of files, or any file of the program, and loads the one
# its path names (test/load_graph/computed_*).
# The load record's points of a program with a .load-record are those it
# lists.
#
# Each case below is a program (`program NAME SOURCE LIB...`: main.rb from
# SOURCE, and LIB.rb for each LIB, printing its name) and what its
# --dump-ast must hold (`loads NAME BOOTS PATH=FILE...`): the entry's body
# opens with BOOTS boot LoadNodes, in the order --dump-load-graph places
# them, and the program's LoadNodes are exactly the PATH=FILE pairs, the
# path a require names and the end of the path of the file its
# target_file is in the load graph.
SPINEL=${SPINEL:-bin/spinel}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-loadgraph.XXXXXX") || exit 2
trap 'rm -rf "$tmp"' EXIT
ok=1
fail() { echo "load-graph-test: FAIL ($1)"; ok=0; }

program() {
  name=$1 src=$2; shift 2
  mkdir -p "$tmp/cases/$name"
  printf '%b' "$src" > "$tmp/cases/$name/main.rb"
  for lib in "$@"; do printf 'puts "%s"\n' "$lib" > "$tmp/cases/$name/$lib.rb"; done
}

loads() {
  name=$1 boots=$2; shift 2
  t=$tmp/cases/$name/main.rb
  if ! "$SPINEL" --dump-load-graph "$t" >"$tmp/graph" 2>"$tmp/err" ||
     ! "$SPINEL" --dump-ast "$t" >"$tmp/ast" 2>>"$tmp/err"; then
    fail "$name: did not flatten"; sed -n 1,3p "$tmp/err"; return
  fi
  # each LoadNode as its path and its target file
  awk 'FNR == NR { if ($1 == "file") file[$2] = $3; next }
       $1 == "N" && $3 == "LoadNode" { load[$2] = 1 }
       $1 == "S" && $3 == "path" { path[$2] = $4 }
       $1 == "I" && $3 == "target_file" { to[$2] = $4 }
       END { for (id in load) print path[id], file[to[id]] }' "$tmp/graph" "$tmp/ast" > "$tmp/pairs"
  [ "$(wc -l < "$tmp/pairs")" -eq $# ] || { fail "$name: $(wc -l < "$tmp/pairs" | tr -d ' ') LoadNodes, expected $#"; cat "$tmp/pairs"; }
  for want in "$@"; do
    awk -v p="${want%%=*}" -v f="/${want#*=}" '$1 == p && substr($2, length($2) - length(f) + 1) == f { n++ } END { exit n != 1 }' "$tmp/pairs" ||
      { fail "$name: no one LoadNode of \"${want%%=*}\" loads ${want#*=}"; cat "$tmp/pairs"; }
  done
  # the boot LoadNodes open the entry's body, the first placed at 0:-n
  awk -v want="$boots" '
       FNR == NR { if ($1 == "order") order[substr($2, 1, length($2) - 1)] = $3; next }
       $1 == "ROOT" { root = $2 }
       $1 == "R" && $2 == root && $3 == "statements" { st = $4 }
       $1 == "A" && $2 == st && $3 == "body" { n = split($4, body, ",") }
       $1 == "I" && $3 == "boot" { boot[$2] = 1 }
       $1 == "I" && $3 == "target_file" { to[$2] = $4 }
       END { for (k = 0; k < n && (body[k + 1] in boot); k++) ;
             bad = k != want
             for (i = 1; i <= k; i++) { got = order[to[body[i]]]; places = places " " got; bad = bad || got != "0:" (i - 1 - k) }
             if (bad) { print "the entry opens with " k " boot LoadNodes (expected " want "), placed at" places; exit 1 } }' \
    "$tmp/graph" "$tmp/ast" > "$tmp/boot" || fail "$name: $(cat "$tmp/boot")"
}

# requires in a begin's else and ensure, on lines of their own and on one line
program lines 'begin\n  puts "body"\nrescue\n  puts "rescue"\nelse\n  require_relative "a"\nensure\n  require_relative "b"\nend\n' a b
loads lines 0 a=a.rb b=b.rb
program one_line 'begin puts "body"; rescue; puts "rescue"; else require_relative "c"; ensure require_relative "d"; end\n' c d
loads one_line 0 c=c.rb d=d.rb

# libraries CRuby has at boot: Set, Enumerable's methods written in Ruby,
# and the enumerator a break leaves
program boot 's = Set.new([1, 2])\np s.size\np [1, 2].map { |x| break x }\n'
loads boot 3 set=packages/set/set.rb builtins/enumerable=builtins/enumerable.rb builtins/enumerator=builtins/enumerator.rb


# A method that hands its parameter to a wrapper is one too where the call's
# receiver can be the wrapper's. `files NAME FILE...`: the files of the case's
# own that its load graph holds, besides main.rb.
files() {
  name=$1; shift
  "$SPINEL" --dump-load-graph "$tmp/cases/$name/main.rb" >"$tmp/graph" 2>"$tmp/err" || { fail "$name: no load graph"; sed -n 1,3p "$tmp/err"; return; }
  got=$(sed -n "s|^file [0-9]* .*/cases/$name/||p" "$tmp/graph" | grep -v '^main\.rb$' | sort | tr '\n' ' ')
  want=$(for f in "$@"; do echo "$f.rb"; done | sort | tr '\n' ' ')
  [ "$got" = "$want" ] || fail "$name: the graph holds $got, not $want"
}
# (an object's `parse` cannot be the top-level one: the classes add no paths)
program recv_same_name 'def parse(path) = require_relative(path)\nclass C0\n  def parse(s) = @p.parse("#{s}/c0")\nend\nclass C1\n  def parse(s) = @p.parse("#{s}/c1")\nend\nparse("set")\n' set
mkdir -p "$tmp/cases/recv_same_name/set" && : > "$tmp/cases/recv_same_name/set/c0.rb" && : > "$tmp/cases/recv_same_name/set/c1.rb"
files recv_same_name set
# a method that only hands the path on is not reached through an object, nor
# by another constant's name, nor a top-level one; a literal reaches any
program recv_reach 'class Plugins\n  def load_one(n) = require_relative(n)\nend\nclass App\n  def add(n) = @plugins.load_one(n)\nend\nclass Host\n  def put(n) = @app.add(n)\nend\nclass Store\n  def self.read(n) = require_relative(n)\n  def self.fetch(n) = read(n)\nend\ndef other(n) = Elsewhere.fetch(n)\ndef top(n) = require_relative(n)\ndef through(n) = @x.top(n)\nApp.new.add("object")\nHost.new.put("two_objects")\nother("other_constant")\nthrough("object_of_top")\n@y.load_one("literal")\n' object two_objects other_constant object_of_top literal
files recv_reach object literal
# class << Const records Const as the owner (class << self uses the enclosing
# class), and direct wrappers in Class.new / Module.new match receiver calls
# while forwarding wrappers match their owning constant
program recv_owner 'class Loader; end\nclass << Loader\n  def direct(n) = require_relative(n)\n  def step(n) = direct(n)\nend\nclass Outer\n  class << self\n    def s_direct(n) = require_relative(n)\n    def s_step(n) = s_direct(n)\n  end\n  class << Loader\n    def nested_direct(n) = require_relative(n)\n    def nested_step(n) = nested_direct(n)\n  end\nend\nanon_cls = Class.new { def pull_c(n) = require_relative(n) }\nanon_mod = Module.new { def pull_m(n) = require_relative(n) }\nNamedCls = Class.new { def nc_d(n) = require_relative(n); def nc_f(n) = nc_d(n) }\ndef by_loader(n) = Loader.step(n)\ndef by_other_const(n) = Other.step(n)\ndef by_outer_self(n) = Outer.s_step(n)\ndef by_nested_loader(n) = Loader.nested_step(n)\ndef by_outer_wrong(n) = Outer.nested_step(n)\ndef by_anon_cls(n) = @c.pull_c(n)\ndef by_anon_mod(n) = @m.pull_m(n)\ndef by_named_cls(n) = NamedCls.new.nc_f(n)\ndef by_wrong_cls(n) = OtherCls.new.nc_f(n)\nby_loader("s_loader")\nby_other_const("s_other")\nby_outer_self("s_self")\nby_nested_loader("s_nested")\nby_outer_wrong("s_outer_wrong")\nby_anon_cls("anon_cls")\nby_anon_mod("anon_mod")\nby_named_cls("named_cls")\nby_wrong_cls("wrong_cls")\n' s_loader s_other s_self s_nested s_outer_wrong anon_cls anon_mod named_cls wrong_cls
files recv_owner s_loader s_self s_nested anon_cls anon_mod named_cls


# ---- compiled: each file's top level at its load ----
for e in test/load_graph/*.rb.expected; do
  t=${e%.expected}
  b=$(basename "$t" .rb)
  want=$(sed -n '1,5s/^# spinel: exit \([0-9][0-9]*\)$/\1/p' "$t")
  if "$SPINEL" "$t" -o "$tmp/$b" >"$tmp/$b.c.out" 2>&1; then
    "$tmp/$b" >"$tmp/$b.run" 2>/dev/null
    got=$?
    cmp -s "$tmp/$b.run" "$e" ||
      { fail "$t does not print its .expected"; diff "$e" "$tmp/$b.run" | sed -n 1,10p; }
    [ "$got" -eq "${want:-0}" ] || fail "$t exits $got, not ${want:-0}"
  else
    fail "$t did not compile"; sed -n 1,5p "$tmp/$b.c.out"
  fi
done

# A require that names no file warns that it raises LoadError when it runs,
# unless the rescue clause its begin runs for it catches that LoadError
# (the fat-binary fallback, rescue_runs_main.rb)
grep -q "cannot load such file" "$tmp/rescue_runs_main.c.out" &&
  fail "a require whose LoadError a rescue catches warned"
grep -q "load_error_uncaught_main.rb:5: cannot load such file -- load_error_uncaught_no_such_lib" "$tmp/load_error_uncaught_main.c.out" ||
  fail "a require of no file did not warn"

# Gem.find_files does not find a plugin the program does not require: the
# compiler names it, and says nothing where every match is in the program
grep -q 'gem_find_files_left_out.rb:[0-9]*: Gem.find_files("gfl/\*_plugin.rb") does not find what the program does not require: gfl/one_plugin.rb, gfl/two_plugin.rb$' "$tmp/gem_find_files_left_out.c.out" ||
  fail "the plugins Gem.find_files leaves out are not named"
grep -q "Gem.find_files" "$tmp/gem_find_files_plugins.c.out" &&
  fail "Gem.find_files warned of plugins the program has"

# ---- the load record: a test/load_graph program with a .load-record dumps
# those points (--dump-load-record, analyze_elab.c) ----
for e in test/load_graph/*.rb.load-record; do
  t=${e%.load-record}
  "$SPINEL" --dump-load-record "$t" >"$tmp/record" 2>"$tmp/record.err" ||
    { fail "$t: no load record"; sed -n 1,5p "$tmp/record.err"; }
  cmp -s "$tmp/record" "$e" || { fail "$t's load record is not its .load-record"; diff "$e" "$tmp/record" | sed -n 1,10p; }
done

# A loop over a glob that requires each file takes the files beside the
# program (test/load_graph/glob_requires.rb), and those alone: a glob of the
# directory the compiler runs in, or of an absolute path, is the run's to
# read. The files it would name do not parse, so one read is a failure.
mkdir -p "$tmp/glob/prog" "$tmp/glob/cwd/lib" "$tmp/glob/run"
printf 'def (\n' > "$tmp/glob/cwd/lib/one.rb"
cat > "$tmp/glob/prog/main.rb" <<EOF
Dir["lib/*.rb"].sort.each { |f| require f }
Dir.glob("./lib/*.rb").each { |f| require f }
Dir[File.expand_path("lib/*.rb")].each { |f| require f }
Dir[File.join(Dir.pwd, "lib", "*.rb")].each { |f| require f }
Dir["$tmp/glob/cwd/lib/*.rb"].each { |f| require f } if ARGV[0]
Dir[File.expand_path("$tmp/glob/cwd/lib/*.rb", __dir__)].each { |f| puts File.basename(f) }
puts "main"
EOF
printf 'Dir["%s/glob/cwd/lib/*.rb"].each { |f| require f }\n' "$tmp" > "$tmp/glob/prog/abs.rb"
printf 'Dir[File.expand_path("%s/glob/cwd/lib/*.rb", __dir__)].each { |f| require f }\n' "$tmp" > "$tmp/glob/prog/abs_dir.rb"
case "$SPINEL" in /*) glob_sp=$SPINEL ;; *) glob_sp=$PWD/$SPINEL ;; esac
for t in main abs abs_dir; do
  if (cd "$tmp/glob/cwd" && "$glob_sp" "$tmp/glob/prog/$t.rb" -o "$tmp/glob/$t") >"$tmp/glob/$t.out" 2>&1; then
    (cd "$tmp/glob/cwd" && "$glob_sp" --dump-load-graph "$tmp/glob/prog/$t.rb") 2>/dev/null | grep -q "glob/cwd" &&
      fail "a glob outside the program's tree was read when it compiled ($t)"
  else
    fail "a glob outside the program's tree did not compile ($t)"; sed -n 1,5p "$tmp/glob/$t.out"
  fi
done
[ "$(cd "$tmp/glob/run" && "$tmp/glob/main" 2>&1)" = "one.rb
main" ] || fail "a glob outside the program's tree is not read as the program runs"

# A raise in a required file leaves its load with the frames it was raised
# with: a --debug build's report of it names the raising method first, not
# the load the exception passes through.
mkdir "$tmp/bt"
printf 'def helper\n  raise ArgumentError, "bad"\nend\nhelper\n' > "$tmp/bt/lib.rb"
printf 'puts "before"\nrequire_relative "lib"\n' > "$tmp/bt/main.rb"
if "$SPINEL" --debug --no-inline-hot "$tmp/bt/main.rb" -o "$tmp/bt/bin" >/dev/null 2>&1; then
  "$tmp/bt/bin" >/dev/null 2>"$tmp/bt/err"
  head -1 "$tmp/bt/err" | grep -q "lib.rb:\([0-9]*:\)\{0,1\}in .helper': bad (ArgumentError)" ||
    { fail "a raise in a required file lost its frames"; cat "$tmp/bt/err"; }
else
  fail "bt did not compile"
fi

# A required file's top level is CRuby's `<top (required)>` frame in its own
# file, and the load below it `Kernel#require` / `Kernel#require_relative` at
# the requiring line, through two levels: in caller(0) at a file's top
# level, in an uncaught raise's report, and in the report of the LoadError
# of a require that names no file. The runtime reads a frame's line with
# addr2line (Linux) or atos (macOS); without it a frame has no line, and a
# frame in the runtime's C cannot take its caller's file either, so then
# only the frames' names are checked.
# frames WANT GOT: each line of GOT, from the last `/` on (from `in ` on,
# names only), matches WANT's
frames() {
  if [ -n "$names_only" ]; then cut='s|^.*:in |in |'; else cut='s|^.*/||'; fi
  sed "$cut" "$1" > "$1.cut"; sed "$cut" "$2" > "$2.cut"
  paste "$1.cut" "$2.cut" | while IFS='	' read -r w g; do
    printf '%s\n' "$g" | grep -q "^$w\$" || echo "want $w, got $g"; done
}
mkdir "$tmp/frames"
printf 'puts "a"\nrequire "frames_b"\n' > "$tmp/frames/a.rb"
printf 'def helper\n  raise ArgumentError, "bad"\nend\nhere = caller(0)\nputs here\nhelper if ARGV.empty?\nrequire "frames_none"\n' > "$tmp/frames/frames_b.rb"
printf 'puts "main"\nrequire_relative "a"\n' > "$tmp/frames/main.rb"
if "$SPINEL" --debug --no-inline-hot -I "$tmp/frames" "$tmp/frames/main.rb" -o "$tmp/frames/bin" >/dev/null 2>&1; then
  "$tmp/frames/bin" > "$tmp/frames/out" 2>"$tmp/frames/err"
  "$tmp/frames/bin" x >/dev/null 2>"$tmp/frames/lerr"
  n='\([0-9]*:\)\{0,1\}'; n2=$n n4=$n n6=$n n7=$n
  case "$(uname -s)" in Linux) sym=addr2line;; Darwin) sym=atos;; *) sym=;; esac
  names_only=
  if [ -n "$sym" ] && command -v "$sym" >/dev/null 2>&1; then n2=2: n4=4: n6=6: n7=7:
  elif [ -n "$sym" ]; then
    names_only=1 n2= n4= n6= n7=
    echo "load-graph-test: no $sym here, so the --debug frames' lines and files go unchecked (only their names)"
  fi
  below="a.rb:${n2}in .Kernel#require'
a.rb:${n2}in .<top (required)>'
main.rb:${n2}in .Kernel#require_relative'
main.rb:${n2}in .<main>'"
  printf '%s\n' "frames_b.rb:${n4}in .<top (required)>'" "$below" > "$tmp/frames/want"
  sed -n '3,$p' "$tmp/frames/out" > "$tmp/frames/got"
  frames "$tmp/frames/want" "$tmp/frames/got" > "$tmp/frames/bad"
  [ -s "$tmp/frames/bad" ] && { fail "caller(0) at a required file's top level"; cat "$tmp/frames/bad"; }
  printf '%s\n' "frames_b.rb:${n2}in .helper': bad (ArgumentError)" "frames_b.rb:${n6}in .<top (required)>'" "$below" > "$tmp/frames/want"
  frames "$tmp/frames/want" "$tmp/frames/err" > "$tmp/frames/bad"
  [ -s "$tmp/frames/bad" ] && { fail "an uncaught raise in a required file's method"; cat "$tmp/frames/bad"; }
  printf '%s\n' "frames_b.rb:${n7}in .Kernel#require': cannot load such file -- frames_none (LoadError)" "frames_b.rb:${n7}in .<top (required)>'" "$below" > "$tmp/frames/want"
  frames "$tmp/frames/want" "$tmp/frames/lerr" > "$tmp/frames/bad"
  [ -s "$tmp/frames/bad" ] && { fail "the LoadError of a require that names no file"; cat "$tmp/frames/bad"; }
else
  fail "frames did not compile"
fi

# A computed path names a file as CRuby finds one: an absolute path exactly,
# `./` from the directory the program runs in, a bare feature on the load
# path (-I here) and no other file of the same name beside it.
mkdir "$tmp/exact" "$tmp/exact/root"
printf 'puts "root dup"\n' > "$tmp/exact/root/dup.rb"
printf 'puts "beside dup"\n' > "$tmp/exact/dup.rb"
cat > "$tmp/exact/main.rb" <<'RB'
def pull(path) = require(path)
def never
  require "dup"
  require_relative "dup"
end
p pull("dup")
p pull("./dup")
p pull("dup")
p pull(File.join(__dir__, "dup"))
begin
  pull("dup/dup")
rescue LoadError => e
  p e.class
end
RB
if "$SPINEL" -I "$tmp/exact/root" "$tmp/exact/main.rb" -o "$tmp/exact/bin" >"$tmp/exact/cc" 2>&1; then
  (cd "$tmp/exact" && ./bin > out 2>&1) || fail "exact exits $?"
  printf 'root dup\ntrue\nbeside dup\ntrue\nfalse\nfalse\nLoadError\n' | cmp -s - "$tmp/exact/out" ||
    { fail "a computed path did not name the file CRuby finds"; cat "$tmp/exact/out"; }
else
  fail "exact did not compile"; sed -n 1,3p "$tmp/exact/cc"
fi

# A computed path that runs through a symlink names the file it points to,
# as CRuby's does: a require_relative of a symlinked file in a symlinked
# directory runs the file, and one of the symlink or an absolute path
# through the directory's link answers false once it has run.
mkdir "$tmp/link" "$tmp/link/sub"
printf 'puts "lib ran"\n' > "$tmp/link/sub/lib.rb"
ln -s lib.rb "$tmp/link/sub/alias.rb"
ln -s sub "$tmp/link/linkdir"
cat > "$tmp/link/main.rb" <<'RB'
def pull(path) = require_relative(path)
p pull("linkdir/alias")
require_relative "sub/lib"
p pull("sub/alias")
p require(File.join(__dir__, "linkdir", "lib"))
RB
if "$SPINEL" "$tmp/link/main.rb" -o "$tmp/link/bin" >"$tmp/link/cc" 2>&1; then
  "$tmp/link/bin" > "$tmp/link/out" 2>&1 || fail "link exits $?"
  printf 'lib ran\ntrue\nfalse\nfalse\n' | cmp -s - "$tmp/link/out" ||
    { fail "a computed path through a symlink did not name the file it points to"; cat "$tmp/link/out"; }
else
  fail "link did not compile"; sed -n 1,3p "$tmp/link/cc"
fi

# ...also where the symlink `alias.rb` points to a file of another name
# (`impl.txt`): a computed require of the feature runs it, and one through
# a second symlink to it, an absolute path or a literal require of the
# feature answers false after, as CRuby's do.
mkdir "$tmp/link_ext" "$tmp/link_ext/inc"
printf 'puts "impl ran"\n' > "$tmp/link_ext/inc/impl.txt"
ln -s impl.txt "$tmp/link_ext/inc/alias.rb"
ln -s impl.txt "$tmp/link_ext/inc/alias2.rb"
cat > "$tmp/link_ext/main.rb" <<'RB'
def pull(path) = require(path)
def never = require("alias")
p pull("alias")
p pull("alias2")
p pull(File.join(__dir__, "inc", "alias"))
p require("alias")
RB
if "$SPINEL" -I "$tmp/link_ext/inc" "$tmp/link_ext/main.rb" -o "$tmp/link_ext/bin" >"$tmp/link_ext/cc" 2>&1; then
  "$tmp/link_ext/bin" > "$tmp/link_ext/out" 2>&1 || fail "link_ext exits $?"
  printf 'impl ran\ntrue\nfalse\nfalse\nfalse\n' | cmp -s - "$tmp/link_ext/out" ||
    { fail "a computed path through a symlink to a file of another name did not name it"; cat "$tmp/link_ext/out"; }
else
  fail "link_ext did not compile"; sed -n 1,3p "$tmp/link_ext/cc"
fi

# The run-time $LOAD_PATH starts as CRuby's does: the directories from -I,
# then the library roots, so a bare computed path searches them in order and
# a directory the program adds comes after (<<, push, insert past the -I
# directories, or the same one twice) or before (unshift, insert at 0). Two
# files of one name, in the -I directory and in the one the program adds.
mkdir "$tmp/order" "$tmp/order/inc" "$tmp/order/app"
printf 'puts "inc"\n' > "$tmp/order/inc/dup.rb"
printf 'puts "app"\n' > "$tmp/order/app/dup.rb"
order() {   # NAME STATEMENT EXPECTED-OUTPUT
  mkdir "$tmp/order/$1"
  printf 'if ARGV.size > 5\n  require_relative "../inc/dup"\n  require_relative "../app/dup"\nend\n%s\ndef load_it(n) = require(n)\np load_it("dup")\np load_it("dup")\n' \
    "$2" > "$tmp/order/$1/main.rb"
  if "$SPINEL" -I "$tmp/order/inc" "$tmp/order/$1/main.rb" -o "$tmp/order/$1/bin" >"$tmp/order/$1/cc" 2>&1; then
    "$tmp/order/$1/bin" > "$tmp/order/$1/out" 2>&1 || fail "order $1 exits $?"
    printf '%s\n' "$3" | cmp -s - "$tmp/order/$1/out" || { fail "order $1: \$LOAD_PATH did not search as CRuby's does"; cat "$tmp/order/$1/out"; }
  else
    fail "order $1 did not compile"; sed -n 1,3p "$tmp/order/$1/cc"
  fi
}
app='File.join(__dir__, "..", "app")'
order append "\$LOAD_PATH << $app" 'inc
true
false'
order push "\$LOAD_PATH.push $app" 'inc
true
false'
order twice "\$LOAD_PATH << $app
\$LOAD_PATH << $app" 'inc
true
false'
order unshift "\$LOAD_PATH.unshift $app" 'app
true
false'
order insert0 "\$LOAD_PATH.insert(0, $app)" 'app
true
false'
order insert1 "\$LOAD_PATH.insert(1, $app)" 'inc
true
false'

# A literal require searches the load path in the same order, at compile
# time: a directory the program puts in front (unshift, prepend) comes
# before the -I directories, also one that is an -I directory already, and
# the last one put in front first; one it appends comes after them. The
# computed require after it names the file the literal one loaded.
mkdir "$tmp/order/app2"
printf 'puts "app2"\n' > "$tmp/order/app2/dup.rb"
lorder() {   # NAME STATEMENTS EXPECTED-FIRST-LINE -I-DIR...
  lo_name=$1 lo_stmts=$2 lo_want=$3; shift 3
  mkdir "$tmp/order/$lo_name"
  printf '%s\nrequire "dup"\ndef load_it(n) = require(n)\np load_it("dup")\n' "$lo_stmts" > "$tmp/order/$lo_name/main.rb"
  for d in "$@"; do set -- "$@" -I "$tmp/order/$d"; shift; done   # (each -I and its directory one word)
  if "$SPINEL" "$@" "$tmp/order/$lo_name/main.rb" -o "$tmp/order/$lo_name/bin" >"$tmp/order/$lo_name/cc" 2>&1; then
    "$tmp/order/$lo_name/bin" > "$tmp/order/$lo_name/out" 2>&1 || fail "order $lo_name exits $?"
    printf '%s\nfalse\n' "$lo_want" | cmp -s - "$tmp/order/$lo_name/out" ||
      { fail "order $lo_name: a literal require did not search as CRuby's does"; cat "$tmp/order/$lo_name/out"; }
  else
    fail "order $lo_name did not compile"; sed -n 1,3p "$tmp/order/$lo_name/cc"
  fi
}
app2='File.join(__dir__, "..", "app2")'
lorder lit_unshift "\$LOAD_PATH.unshift $app" app inc
lorder lit_prepend "\$LOAD_PATH.prepend $app" app inc
lorder lit_append "\$LOAD_PATH << $app" inc inc
lorder lit_unshift_inc "\$LOAD_PATH.unshift $app" app inc app
lorder lit_append_unshift "\$LOAD_PATH << $app2
\$LOAD_PATH.unshift $app" app inc
lorder lit_unshift_twice "\$LOAD_PATH.unshift $app
\$LOAD_PATH.unshift $app2" app2 inc

# A symlinked -I directory is in $LOAD_PATH as written (File.expand_path
# does not resolve it) and still names the program's file; the feature root
# after the -I directories is a directory that exists.
mkdir "$tmp/order/sym"
ln -s "$tmp/order/inc" "$tmp/order/sym/lnk"
printf 'if ARGV.size > 5\n  require_relative "../inc/dup"\nend\np $LOAD_PATH[0].end_with?("/sym/lnk")\np File.directory?($LOAD_PATH[1])\ndef load_it(n) = require(n)\np load_it("dup")\n' > "$tmp/order/sym/main.rb"
if "$SPINEL" -I "$tmp/order/sym/lnk" "$tmp/order/sym/main.rb" -o "$tmp/order/sym/bin" >"$tmp/order/sym/cc" 2>&1; then
  "$tmp/order/sym/bin" > "$tmp/order/sym/out" 2>&1 || fail "sym exits $?"
  printf 'true\ntrue\ninc\ntrue\n' | cmp -s - "$tmp/order/sym/out" ||
    { fail "a symlinked -I directory was not on \$LOAD_PATH as written, or did not name its file"; cat "$tmp/order/sym/out"; }
else
  fail "sym did not compile"; sed -n 1,3p "$tmp/order/sym/cc"
fi

# A library (--ext-init) runs its top level in its init function, not in
# main: the init starts $LOAD_PATH as main does, so a computed path there
# searches the -I directories too. A pure-C host runs the init, as
# `make ext-test`'s do.
mkdir "$tmp/ext" "$tmp/ext/inc"
printf 'puts "xlib"\n' > "$tmp/ext/inc/xlib.rb"
printf 'def never = require("xlib")\nname = ARGV.empty? ? "xlib" : ARGV.first\np require(name)\n' > "$tmp/ext/main.rb"
printf 'void spx_lp(void);\nint main(void) { spx_lp(); return 0; }\n' > "$tmp/ext/host.c"
rt=$(dirname "$SPINEL")/../lib
# backtrace(3), which the runtime archive calls, is libexecinfo's on the BSDs
case "$(uname -s)" in FreeBSD|NetBSD|OpenBSD) xlibs=-lexecinfo ;; *) xlibs= ;; esac
if "$SPINEL" -I "$tmp/ext/inc" -c --no-line-map --ext-init spx_lp "$tmp/ext/main.rb" -o "$tmp/ext/out.c" >"$tmp/ext/cc" 2>&1 &&
   ${CC:-cc} -O1 -w -I"$rt" "$tmp/ext/host.c" "$tmp/ext/out.c" "$rt/libspinel_rt.a" $xlibs -lm -o "$tmp/ext/host" >>"$tmp/ext/cc" 2>&1; then
  "$tmp/ext/host" > "$tmp/ext/out" 2>&1 || fail "ext host exits $?"
  printf 'xlib\ntrue\n' | cmp -s - "$tmp/ext/out" ||
    { fail "a library's top level did not find a file on its -I directory"; cat "$tmp/ext/out"; }
else
  fail "ext did not build"; sed -n 1,3p "$tmp/ext/cc"
fi

# A file beside the program is on its load path only where the program puts
# its directory there ($LOAD_PATH.unshift __dir__). A literal require finds
# it after a statement of a top level that does, and a computed one finds it
# whenever the program's $LOAD_PATH holds it as the require runs; either is
# a LoadError before, as CRuby has it.
mkdir "$tmp/lp_no" "$tmp/lp_yes" "$tmp/lp_before" "$tmp/lp_cond" "$tmp/lp_cbefore" "$tmp/lp_ccond"
for d in lp_no lp_yes lp_before lp_cond lp_cbefore lp_ccond; do printf 'puts "x loaded"\n' > "$tmp/$d/x.rb"; done
printf 'def pull(path) = require(path)\ndef never = require_relative("x")\nbegin\n  pull("x")\nrescue LoadError => e\n  p e.class\nend\n' > "$tmp/lp_no/main.rb"
printf '$LOAD_PATH.unshift __dir__\ndef pull(path) = require(path)\ndef never = require_relative("x")\np pull("x")\np pull("x")\np require("x")\n' > "$tmp/lp_yes/main.rb"
printf 'def never = require_relative("x")\nbegin\n  require "x"\nrescue LoadError => e\n  p e.class\nend\n$LOAD_PATH.unshift __dir__\np require("x")\n' > "$tmp/lp_before/main.rb"
printf '$LOAD_PATH.unshift __dir__ if false\ndef never = require_relative("x")\nbegin\n  require "x"\nrescue LoadError => e\n  p e.class\nend\n' > "$tmp/lp_cond/main.rb"
printf 'def pull(path) = require(path)\ndef never = require_relative("x")\nbegin\n  pull("x")\nrescue LoadError => e\n  p e.class\nend\n$LOAD_PATH.unshift __dir__\np pull("x")\n' > "$tmp/lp_cbefore/main.rb"
printf '$LOAD_PATH.unshift __dir__ if ARGV.empty?\ndef pull(path) = require(path)\ndef never = require_relative("x")\np pull("x")\n' > "$tmp/lp_ccond/main.rb"
for d in lp_no lp_yes lp_before lp_cond lp_cbefore lp_ccond; do
  if "$SPINEL" "$tmp/$d/main.rb" -o "$tmp/$d/bin" >"$tmp/$d/cc" 2>&1; then "$tmp/$d/bin" > "$tmp/$d/out" 2>&1 || fail "$d exits $?"
  else fail "$d did not compile"; sed -n 1,3p "$tmp/$d/cc"; fi
done
printf 'LoadError\n' | cmp -s - "$tmp/lp_no/out" || { fail "a bare computed path found a file beside the program, which is not on the load path"; cat "$tmp/lp_no/out"; }
printf 'x loaded\ntrue\nfalse\nfalse\n' | cmp -s - "$tmp/lp_yes/out" || { fail "a bare computed path did not find a file on the load path the program wrote"; cat "$tmp/lp_yes/out"; }
printf 'LoadError\nx loaded\ntrue\n' | cmp -s - "$tmp/lp_before/out" || { fail "a require found a directory the program put on its load path after it"; cat "$tmp/lp_before/out"; }
printf 'LoadError\nx loaded\ntrue\n' | cmp -s - "$tmp/lp_cbefore/out" || { fail "a computed path found a directory the program put on its load path after it ran"; cat "$tmp/lp_cbefore/out"; }
printf 'x loaded\ntrue\n' | cmp -s - "$tmp/lp_ccond/out" || { fail "a computed path missed a directory a conditional statement put on the load path when it ran"; cat "$tmp/lp_ccond/out"; }
printf 'LoadError\n' | cmp -s - "$tmp/lp_cond/out" || { fail "a require found a directory a conditional statement may have put on the load path"; cat "$tmp/lp_cond/out"; }

# refused NAME MESSAGE: $tmp/NAME/main.rb refuses with MESSAGE
refused() {
  if "$SPINEL" "$tmp/$1/main.rb" -o "$tmp/$1/bin" >"$tmp/$1/out" 2>&1; then
    fail "$1 compiled"
  else
    grep -qF -- "$2" "$tmp/$1/out" || { fail "$1 refused without naming why"; sed -n 1,3p "$tmp/$1/out"; }
  fi
}
mkdir "$tmp/lambda_block_refusals"
printf 'require_relative "lib"\n' > "$tmp/lambda_block_refusals/main.rb"
for source in \
  'proc { return 1 }' \
  'Proc.new { return 1 }' \
  '[1].each { return 1 }' \
  'tap { return 1 }' \
  'lambda { proc { return 1 }.call; 2 }' \
  'lambda { Proc.new { return 1 }.call; 2 }' \
  'L = lambda { inner = lambda { return 2 }; inner.call; 3 }; p L.call' \
  'def hold(&blk); $kept = blk; end; lambda { hold { return 1 }; 2 }' \
  'lambda { [2, 1].sort { return 1 }; 2 }' \
  'lambda(1) { return 1 }' \
  'def lambda; yield; end; lambda { return 1 }' \
  'module Kernel; def lambda; yield; end; end; lambda { return 1 }' \
  'class Object; def lambda; yield; end; end; lambda { return 1 }' \
  'module M; def self.lambda; yield; end; lambda { return 1 }; end' \
  'module M; def lambda; yield; end; end; module N; extend M if ARGV.empty?; lambda { return 1 }; end' \
  'module Kernel; [:bda].each { |k| define_method("lam#{k}") { 1 } }; end; lambda { return 1 }' \
  'undef lambda; lambda { return 1 }' \
  'module Kernel; remove_method :lambda; end; lambda { return 1 }' \
  'def Kernel.lambda; yield; end; ::Kernel.lambda { return 1 }' \
  'module M; module Kernel; def self.lambda; yield; end; end; Kernel.lambda { return 1 }; end' \
  'Kernel = Object; Kernel.lambda { return 1 }'
do
  printf '%s\n' "$source" > "$tmp/lambda_block_refusals/lib.rb"
  refused lambda_block_refusals 'a `return` in a block at a required file'
done

mkdir "$tmp/autoload" "$tmp/entry" "$tmp/end" "$tmp/mixin"
# prints NAME OUTPUT: $tmp/NAME/main.rb compiles and prints OUTPUT (its lines joined by `|`)
prints() {
  if "$SPINEL" "$tmp/$1/main.rb" -o "$tmp/$1/bin" >"$tmp/$1/out" 2>&1; then
    got=$("$tmp/$1/bin" 2>&1 | tr '\n' '|')
    [ "$got" = "$2" ] || { fail "$1 prints '$got', not '$2'"; sed -n 1,8p "$tmp/$1/main.rb"; }
  else
    fail "$1 did not compile"; sed -n 1,3p "$tmp/$1/out"; sed -n 1,8p "$tmp/$1/main.rb"
  fi
}
# An autoload at file level loads its file before the first statement after
# it that reaches the constant, as a require of the path there does: by its
# name, or through a method it calls; at the end of the file when none does.
printf 'puts "loaded"\nmodule Lib; def hi = 1; class Box; end; end\n' > "$tmp/autoload/lib.rb"
printf 'autoload :Lib, File.join(__dir__, "lib")\nputs "main"\np Lib\n' > "$tmp/autoload/main.rb"
prints autoload 'main|loaded|Lib|'
printf 'autoload :Lib, File.join(__dir__, "lib")\ndef inner = Lib\ndef outer = inner\nputs "main"\np outer\nputs "end"\n' > "$tmp/autoload/main.rb"
prints autoload 'main|loaded|Lib|end|'
printf 'autoload :Lib, File.join(__dir__, "lib")\nputs "main"\n' > "$tmp/autoload/main.rb"
prints autoload 'main|loaded|'
# a class body runs where it stands, and the load stands in it
printf 'module Outer\n  autoload :Lib, File.join(__dir__, "lib")\n  puts "body"\n  class Base; include Lib; end\n  puts "end"\nend\n' > "$tmp/autoload/main.rb"
prints autoload 'body|loaded|end|'
# under a condition, only when the call ran
printf 'autoload :Lib, File.join(__dir__, "lib") if ARGV.empty?\nputs "main"\np Lib\n' > "$tmp/autoload/main.rb"
prints autoload 'main|loaded|Lib|'
printf 'autoload :Lib, File.join(__dir__, "lib") unless ARGV.empty?\nputs "main"\np defined?(Lib)\n' > "$tmp/autoload/main.rb"
prints autoload 'main|nil|'
# in a method body or a block, where the call runs
printf 'def reg = autoload(:Lib, File.join(__dir__, "lib"))\nputs "main"\nreg\nputs "end"\np Lib\n' > "$tmp/autoload/main.rb"
prints autoload 'main|loaded|end|Lib|'
printf '[1].each { autoload :Lib, File.join(__dir__, "lib") }\nputs "main"\np Lib\n' > "$tmp/autoload/main.rb"
prints autoload 'loaded|main|Lib|'
# A method of the program named autoload that does not call super takes the
# calls that reach it: they load nothing.
cat > "$tmp/autoload/main.rb" <<'RUBY'
def autoload(*) = puts("user top")
autoload(:Lib, File.join(__dir__, "lib"))
RUBY
prints autoload 'user top|'
cat > "$tmp/autoload/main.rb" <<'RUBY'
module Lazy
  def autoload(*) = puts("user mixin")
end
module Holder
  extend Lazy
  autoload :Lib, File.join(__dir__, "lib")
end
RUBY
prints autoload 'user mixin|'
for change in \
  'class Module; def autoload(*) = puts("own"); end' \
  'class Class; def autoload(*) = puts("own"); end' \
  'def Holder.autoload(*) = puts("own")' \
  'class Holder; def self.autoload(*) = puts("own"); end' \
  'class Holder; class << self; def autoload(*) = puts("own"); end; end'; do
  cat > "$tmp/autoload/main.rb" <<RUBY
class Holder; end
$change
class Holder
  autoload :Lib, File.join(__dir__, "lib")
end
RUBY
  prints autoload 'own|'
done
# One a class's own chain does not reach (Module#autoload comes before
# Object's and Kernel's methods, and Class's are no module's) leaves the
# registration, which loads the file.
for change in \
  'class Object; def autoload(*) = puts("own"); end' \
  'module Kernel; def autoload(*) = puts("own"); end' \
  'def autoload(*) = puts("own")' \
  'class Other; def self.autoload(*) = puts("own"); end' \
  'class Other; def autoload(*) = puts("own"); end'; do
  cat > "$tmp/autoload/main.rb" <<RUBY
class Holder; end
$change
class Holder
  autoload :Lib, File.join(__dir__, "lib")
end
RUBY
  prints autoload 'loaded|'
done
printf 'class Class; def autoload(*) = puts("own"); end\nmodule Holder\n  autoload :Lib, File.join(__dir__, "lib")\nend\n' > "$tmp/autoload/main.rb"
prints autoload 'loaded|'
# One whose body calls super wraps the registration: the call loads the file
# it names, and a call that names none is refused.
cat > "$tmp/autoload/main.rb" <<'RUBY'
module Lazy
  def autoload(name, path = nil) = super(name, path || "#{name}.rb")
end
module Holder
  extend Lazy
  autoload :Lib, File.join(__dir__, "lib")
end
p Lib
RUBY
prints autoload 'loaded|Lib|'
cat > "$tmp/autoload/main.rb" <<'RUBY'
module Lazy
  def autoload(name, path = nil) = super(name, path || "#{name}.rb")
end
module Holder
  extend Lazy
  autoload :Lib
end
RUBY
refused autoload "an autoload call through the program's own autoload, which calls super, names no path"
# A call the trees do not settle between a method of the program and the
# builtin is refused: a method made or removed by its name, a mixin that
# may not run, a constant holding a class made at run time.
cat > "$tmp/autoload/main.rb" <<'RUBY'
class Holder
  def x(*) = puts("user alias")
  alias_method :autoload, :x
  def run
    autoload(:Lib, File.join(__dir__, "lib"))
  end
end
Holder.new.run
RUBY
refused autoload "an autoload call that may run a method of the program named autoload or the builtin one"
cat > "$tmp/autoload/main.rb" <<'RUBY'
module Lazy
  def autoload(*) = puts("user mixin")
end
module Holder
  extend Lazy if ARGV.empty?
  autoload :Lib, File.join(__dir__, "lib")
end
RUBY
refused autoload "an autoload call that may run a method of the program named autoload or the builtin one"
for change in \
  'class Module; undef autoload; def method_missing(*) = nil; end' \
  'class Module; remove_method :autoload; end' \
  'class Module; define_method(:autoload) { |*| nil }; end' \
  'class Base; def self.autoload(*) = nil; end; Holder = Class.new(Base)' \
  'module Lazy; def autoload(*) = nil; end; class Base; def self.inherited(k) = k.extend(Lazy); end'; do
  cat > "$tmp/autoload/main.rb" <<RUBY
$change
class Holder
  autoload :Lib, File.join(__dir__, "lib")
end
RUBY
  refused autoload "an autoload call that may run a method of the program named autoload or the builtin one"
done
# What a pending registration kept refused is a constant like any other
# once its file has loaded: a mixin outside a plain class-body statement, a
# scoped read through a builtin class, autoload?, a header in its scope.
printf 'autoload :Lib, File.join(__dir__, "lib")\ninclude Lib\np hi\n' > "$tmp/autoload/main.rb"
prints autoload 'loaded|1|'
for form in 'include Lib if ARGV.empty?' 'send(:include, Lib)'; do
  printf 'autoload :Lib, File.join(__dir__, "lib")\nclass Holder\n  %s\nend\np Holder.new.hi\n' "$form" > "$tmp/autoload/main.rb"
  prints autoload 'loaded|1|'
done
printf 'autoload :Lib, File.join(__dir__, "lib")\nbegin\n  String::Lib\nrescue NameError\n  puts "ne"\nend\n' > "$tmp/autoload/main.rb"
prints autoload 'loaded|ne|'
printf 'autoload :Lib, File.join(__dir__, "lib")\np Object.autoload?(:Lib)\n' > "$tmp/autoload/main.rb"
prints autoload 'nil|loaded|'
printf 'autoload :Lib, File.join(__dir__, "lib")\nmodule M; def m = 2; end\nclass Lib::Box; include M; end\np Lib::Box.new.m\n' > "$tmp/autoload/main.rb"
prints autoload 'loaded|2|'
printf 'autoload :Lib, File.join(__dir__, "lib")\nmodule M; def m = 2; end\nLib::Box.include(M)\np Lib::Box.new.m\n' > "$tmp/autoload/main.rb"
prints autoload 'loaded|2|'
# ...and so is a registration in a class body with a rescue or an ensure clause
for body in 'class Holder' 'module Holder'; do
  printf '%s\n  autoload :Lib, File.join(__dir__, "lib")\nensure\n  puts "clause"\nend\n' "$body" > "$tmp/autoload/main.rb"
  prints autoload 'clause|loaded|'
done
# (a singleton class body with one runs its statements too)
for clause in rescue ensure; do
  printf 'class Holder; end; class << Holder\n  autoload :Lib, File.join(__dir__, "lib")\n%s\n  puts "clause"\nend\n' "$clause" > "$tmp/autoload/main.rb"
  if [ "$clause" = ensure ]; then prints autoload 'clause|loaded|'; else prints autoload 'loaded|'; fi
done
# A name the call computes is not needed: the path alone says what loads.
printf 'autoload ARGV.first || :Lib, File.join(__dir__, "lib")\np Lib\n' > "$tmp/autoload/main.rb"
prints autoload 'loaded|Lib|'
# A feature name with no directory is looked up on the load path, not beside
# the file, and a path the compiler does not read names no file of the
# program: a use of the constant raises the LoadError for a path written out,
# and the require where the autoload runs for one the run computes.
printf 'begin\n  autoload :Lib, "lib"\nrescue LoadError\n  puts "load error"\nend\nbegin\n  Lib\nrescue LoadError\n  puts "at use"\nend\n' > "$tmp/autoload/main.rb"
prints autoload 'at use|'
for form in 'autoload :Lib, ARGV.first.to_s' \
            'path = File.join(__dir__, "lib"); path.replace(File.join(__dir__, "other")); autoload :Lib, path' \
            'path = File.join(__dir__, "lib"); other = path; other.replace(File.join(__dir__, "x")); autoload :Lib, path'; do
  printf 'begin\n  %s\nrescue LoadError\n  puts "load error"\nend\n' "$form" > "$tmp/autoload/main.rb"
  prints autoload 'load error|'
done
printf 'require_relative "main"\n' > "$tmp/entry/lib.rb"
printf 'require_relative "lib"\nputs "main"\n' > "$tmp/entry/main.rb"
refused entry "the program's own entry file"
# a closed set that names it beside another file, of a loop of each...
printf 'puts "lib"\n' > "$tmp/entry/lib.rb"
printf '%%w[lib main].each { |v| require File.join(__dir__, v) } if ARGV.size > 5\n' > "$tmp/entry/main.rb"
refused entry "a computed require may load the program's own entry file"
# ...and of each_with_index, whose first parameter is the word too
printf '%%w[lib main].each_with_index { |v, i| require File.join(__dir__, v) }\n' > "$tmp/entry/main.rb"
refused entry "a computed require may load the program's own entry file"
# on a value no module can be, autoload is the run-time call master makes,
# and its file is not part of the program (one that does not parse included)
printf 'module Lib; end\n' > "$tmp/autoload/lib.rb"
printf 'begin\n  Object.new.autoload(:Lib, File.join(__dir__, "lib"))\nrescue NoMethodError => e\n  p e.class\nend\n' > "$tmp/autoload/main.rb"
if "$SPINEL" "$tmp/autoload/main.rb" -o "$tmp/autoload/bin" >"$tmp/autoload/cc" 2>&1; then
  [ "$("$tmp/autoload/bin")" = "NoMethodError" ] || fail "autoload on Object.new did not raise NoMethodError"
else fail "autoload on Object.new refused"; sed -n 1,3p "$tmp/autoload/cc"; fi
printf 'this is not ruby (\n' > "$tmp/autoload/data.rb"
printf 'class UserAuto\n  def autoload(name, path) = puts("user #{name}")\nend\nUserAuto.new.autoload(:X, File.join(__dir__, "data"))\n' > "$tmp/autoload/main.rb"
if "$SPINEL" "$tmp/autoload/main.rb" -o "$tmp/autoload/bin" >"$tmp/autoload/cc" 2>&1; then
  [ "$("$tmp/autoload/bin")" = "user X" ] || fail "a program's own autoload on an object did not run"
else fail "a program's own autoload on an object parsed its argument's file"; sed -n 1,3p "$tmp/autoload/cc"; fi
# the same on a constant holding the value: no registration, no parse
printf 'INST = Object.new\nbegin\n  INST.autoload(:X, File.join(__dir__, "data"))\nrescue NoMethodError => e\n  p e.class\nend\n' > "$tmp/autoload/main.rb"
if "$SPINEL" "$tmp/autoload/main.rb" -o "$tmp/autoload/bin" >"$tmp/autoload/cc" 2>&1; then
  [ "$("$tmp/autoload/bin")" = "NoMethodError" ] || fail "autoload on a constant holding Object.new did not raise NoMethodError"
else fail "autoload on a constant holding Object.new refused"; sed -n 1,3p "$tmp/autoload/cc"; fi
printf 'class UserAuto\n  def autoload(name, path) = puts("user #{name}")\nend\nINST = UserAuto.new\nINST.autoload(:X, File.join(__dir__, "data"))\n' > "$tmp/autoload/main.rb"
if "$SPINEL" "$tmp/autoload/main.rb" -o "$tmp/autoload/bin" >"$tmp/autoload/cc" 2>&1; then
  [ "$("$tmp/autoload/bin")" = "user X" ] || fail "a program's own autoload on a constant did not run"
else fail "a program's own autoload on a constant parsed its argument's file"; sed -n 1,3p "$tmp/autoload/cc"; fi
# An unrelated definition does not show that a value receiver is shadowed.
cat > "$tmp/autoload/main.rb" <<'RUBY'
module Unrelated
  def autoload(*) = nil
end
module Holder; end
autoload :Other, File.join(__dir__, "lib")
owner = [Holder].first
owner.autoload(:X, File.join(__dir__, "lib"))
puts Holder::X
RUBY
refused autoload "unresolved autoload owner"
# a value that may be a module (CRuby registers on it) stays refused
printf 'module Holder; end\nM = [Holder].first\nM.autoload(:X, File.join(__dir__, "lib"))\np Holder::X\n' > "$tmp/autoload/main.rb"
refused autoload "unresolved autoload registration"
# a send of a string code-eval inside class_eval text or a class body
# marks the load record open; a block send stays readable
for form in \
  'class Box; class_eval %q{send(:class_eval, "def self.autoload(*); nil; end") if false}; end' \
  'class Box; class_eval %q{send(:send, :class_eval, "def self.autoload(*); nil; end") if false}; end' \
  'class Box; class_eval %q{public_send(:module_eval, "def self.autoload(*); nil; end") if false}; end' \
  'class Box; send(:class_eval, "def self.autoload(*); nil; end") if false; end'; do
  printf 'module Holder; end\n%s\nM = [Holder].first\nM.autoload(:X, File.join(__dir__, "lib"))\np Holder::X\n' "$form" > "$tmp/autoload/main.rb"
  refused autoload "calling 'autoload' on a class is not supported in this form"
done
printf 'module Holder; end\nclass Box; class_eval %%q{__send__(:eval, "def self.autoload(*); nil; end") if false}; end\nM = [Holder].first\nM.autoload(:X, File.join(__dir__, "lib"))\np Holder::X\n' > "$tmp/autoload/main.rb"
refused autoload "eval of a runtime string"
printf 'module Holder; end\nclass Box; class_eval %%q{send(:instance_eval, "def autoload(*); nil; end") if false}; end\nM = [Holder].first\nM.autoload(:X, File.join(__dir__, "lib"))\np Holder::X\n' > "$tmp/autoload/main.rb"
refused autoload "instance_eval of a String"
printf 'module Holder; end\nclass Box; class_eval %%q{send(:class_eval) { def ok = 1 }}; end\nM = [Holder].first\nM.autoload(:X, File.join(__dir__, "lib"))\np Holder::X\n' > "$tmp/autoload/main.rb"
refused autoload "unresolved autoload registration"
printf 'module Holder; end\n[Holder].first.autoload(:X, File.join(__dir__, "lib"))\np Holder::X\n' > "$tmp/autoload/main.rb"
refused autoload "unresolved autoload owner"
printf 'class K < Module; end\nK.new.autoload(:X, File.join(__dir__, "lib"))\n' > "$tmp/autoload/main.rb"
refused autoload "unresolved autoload owner"
printf 'class Holder; end\nclass Maker\n  def self.new = Holder\nend\nMaker.new.autoload(:X, File.join(__dir__, "lib"))\n' > "$tmp/autoload/main.rb"
refused autoload "unresolved autoload owner"
printf 'END { puts "lib END" }\nputs "lib"\n' > "$tmp/end/lib.rb"
printf 'require_relative "lib"\nputs "main"\n' > "$tmp/end/main.rb"
# An END block in a required file registers where its load runs it (an
# at_exit), so it runs once, after main, as CRuby runs it.
if "$SPINEL" "$tmp/end/main.rb" -o "$tmp/end/bin" >"$tmp/end/out" 2>&1; then
  "$tmp/end/bin" >"$tmp/end/run" 2>&1
  printf 'lib\nmain\nlib END\n' | cmp -s - "$tmp/end/run" || fail "an END block in a required file did not run after main"
else
  fail "an END block in a required file did not compile"; sed -n 1,3p "$tmp/end/out"
fi
# A top-level include in a required file runs at its require as Object.include.
printf 'include Helpers\n' > "$tmp/mixin/lib.rb"
printf 'module Helpers\n  LEVEL = 1\nend\nrequire_relative "lib"\np LEVEL\n' > "$tmp/mixin/main.rb"
if "$SPINEL" "$tmp/mixin/main.rb" -o "$tmp/mixin/bin" >"$tmp/mixin/out" 2>&1; then
  "$tmp/mixin/bin" >"$tmp/mixin/run" 2>&1
  printf '1\n' | cmp -s - "$tmp/mixin/run" || fail "a top-level include in a required file did not print 1"
else
  fail "a top-level include in a required file did not compile"; sed -n 1,3p "$tmp/mixin/out"
fi
# A top-level include in a conditionally required file still refuses bare calls
# to its methods (CRF_MAIN_CHAIN), as a conditional top-level include in one file does.
mkdir "$tmp/cond_mixin"
printf 'module CondIncMod\n  def from_cond = :yes\nend\ninclude CondIncMod\n' > "$tmp/cond_mixin/lib.rb"
printf 'require_relative "lib" if ARGV.empty?\np (from_cond rescue $!.class)\n' > "$tmp/cond_mixin/main.rb"
refused cond_mixin "a call of a name that a mixin of main or Object defines"
# an include in a required file after a call its module's method would
# answer early: the call reaches what the class had then, as in one file
# (the include's copies are guarded until its statement has run; the
# statements are read in load order)
mkdir "$tmp/late_include"
printf 'module Loud\n  def speak = "LOUD"\nend\nclass Dog\nend\nd = Dog.new\nbegin\n  puts d.speak\nrescue NoMethodError\n  puts "no speak yet"\nend\nclass Dog\n  include Loud\nend\n' > "$tmp/late_include/lib.rb"
printf 'require_relative "lib"\n' > "$tmp/late_include/main.rb"
# a file a method requires, once that method may run ahead of the include,
# as a call in its body may
mkdir "$tmp/late_include_method"
printf 'p C.new.tag\n' > "$tmp/late_include_method/lib.rb"
printf 'module M\n  def tag = "m"\nend\nclass C\nend\ndef load_plugin\n  require_relative "lib"\nend\nbegin\n  load_plugin\nrescue NoMethodError\n  puts "no tag yet"\nend\nclass C\n  include M\nend\n' > "$tmp/late_include_method/main.rb"
for d in late_include late_include_method; do
  if "$SPINEL" "$tmp/$d/main.rb" -o "$tmp/$d/bin" >"$tmp/$d/cc" 2>&1; then
    "$tmp/$d/bin" >"$tmp/$d/out" 2>&1 || fail "$d exits $?"
    case $d in late_include) want='no speak yet' ;; *) want='no tag yet' ;; esac
    printf '%s\n' "$want" | cmp -s - "$tmp/$d/out" || { fail "$d called the module's method before its include ran"; cat "$tmp/$d/out"; }
  else
    fail "$d did not compile"; sed -n 1,3p "$tmp/$d/cc"
  fi
done

# A require whose path no expression tells may name any file of the program,
# so a file it might run first has no fixed place: a file whose require is
# under a condition, one that comes after the method holding the computed
# require, and one a file with no place requires. A file whose require
# precedes the computed one, as a statement of a top level, is placed
# (computed_open_main). An alias with one target version in an unplaced file
# answers without an order comparison; multiple versions still require an
# order and are refused.
mkdir "$tmp/open_cond" "$tmp/open_after" "$tmp/open_nested"
open_lib() { printf 'class OpenMoney\n  def initialize(c) = @c = c\n  def +(o) = OpenMoney.new(@c + o)\n  def cents = @c\nend\n' > "$tmp/$1/lib.rb"; }
open_lib open_cond
printf 'require_relative "lib" if ARGV.empty?\ndef pull(path) = require_relative(path)\nclass OpenMoney\n  alias_method :add, :+\nend\np pull("lib")\np OpenMoney.new(10).add(1).cents\n' > "$tmp/open_cond/main.rb"
open_lib open_after
printf 'def pull(path) = require_relative(path)\nrequire_relative "lib"\nclass OpenMoney\n  alias_method :add, :+\nend\np pull("lib")\np OpenMoney.new(10).add(1).cents\n' > "$tmp/open_after/main.rb"
open_lib open_nested
printf 'require_relative "lib"\n' > "$tmp/open_nested/wrap.rb"
printf 'def setup = require_relative("wrap")\nsetup\ndef pull(path) = require_relative(path)\nclass OpenMoney\n  alias_method :add, :+\nend\np pull("lib")\np OpenMoney.new(10).add(1).cents\n' > "$tmp/open_nested/main.rb"

for d in open_cond open_after open_nested; do
  if "$SPINEL" "$tmp/$d/main.rb" -o "$tmp/$d/bin" >"$tmp/$d/cc" 2>&1; then
    "$tmp/$d/bin" >"$tmp/$d/out" 2>&1 || fail "$d exits $?"
    printf 'false\n11\n' | cmp -s - "$tmp/$d/out" || { fail "$d did not keep the current alias target"; cat "$tmp/$d/out"; }
  else
    fail "$d did not compile"; sed -n 1,3p "$tmp/$d/cc"
  fi
done

# Two versions of the target still need an order: the alias captures the
# first body even though the method loaded later replaces the target name.
mkdir "$tmp/alias_versions"
printf 'class Timer\n  def delay=(n); n + 2; end\nend\n' > "$tmp/alias_versions/lib.rb"
printf 'def boot = require_relative("lib")\nclass Timer\n  def delay=(n); n + 1; end\n  alias_method :delay, :delay=\nend\nboot\np Timer.new.delay(10)\n' > "$tmp/alias_versions/main.rb"
refused alias_versions "the alias reading reads the order of two files"

# `require "lib" unless defined?(C)` still runs where C's autoload is not
# registered before it: inside the load of the file that autoload
# registers, whether C's autoload (guard_in_autoload), another constant's
# autoload of the same file (guard_sibling_autoload) or a plain require
# (guard_plain_require) starts it, and where the registration's
# `module A::B` nested in Outer names ::A::B, not the Outer::A::B the guard
# reads (guard_relative_path). lib.rb then has no fixed place, and the alias
# reading its version is refused rather than placed at the later require.
for d in guard_in_autoload guard_sibling_autoload guard_plain_require guard_relative_path; do
  mkdir -p "$tmp/$d/k"
  printf 'class Timer\n  def delay=(n); n + 2; end\nend\n' > "$tmp/$d/k/lib.rb"
done
printf 'require "k/guarded"\nmodule K\n  class C\n  end\nend\n' > "$tmp/guard_in_autoload/k/c.rb"
printf 'require "k/lib" unless defined?(K::C)\n' > "$tmp/guard_in_autoload/k/guarded.rb"
printf '$LOAD_PATH.unshift __dir__\nclass Timer\n  def delay=(n); n + 1; end\nend\nmodule K\n  autoload :C, "k/c"\nend\nK::C\nclass Timer\n  alias_method :delay, :delay=\nend\np Timer.new.delay(10)\nrequire "k/lib"\n' > "$tmp/guard_in_autoload/main.rb"
refused guard_in_autoload "the alias reading reads the order of two files"
printf 'require "k/guarded"\nmodule K\n  class C\n  end\n  class D\n  end\nend\n' > "$tmp/guard_sibling_autoload/k/c.rb"
printf 'require "k/lib" unless defined?(K::C)\n' > "$tmp/guard_sibling_autoload/k/guarded.rb"
printf '$LOAD_PATH.unshift __dir__\nclass Timer\n  def delay=(n); n + 1; end\nend\nmodule K\n  autoload :C, "k/c"\n  autoload :D, "k/c"\nend\nK::D\nclass Timer\n  alias_method :delay, :delay=\nend\np Timer.new.delay(10)\nrequire "k/lib"\n' > "$tmp/guard_sibling_autoload/main.rb"
refused guard_sibling_autoload "the alias reading reads the order of two files"
cp "$tmp/guard_in_autoload/k/c.rb" "$tmp/guard_in_autoload/k/guarded.rb" "$tmp/guard_plain_require/k/"
printf '$LOAD_PATH.unshift __dir__\nclass Timer\n  def delay=(n); n + 1; end\nend\nmodule K\n  autoload :C, "k/c"\nend\nrequire "k/c"\nclass Timer\n  alias_method :delay, :delay=\nend\np Timer.new.delay(10)\nrequire "k/lib"\n' > "$tmp/guard_plain_require/main.rb"
refused guard_plain_require "the alias reading reads the order of two files"
printf 'module A\n  module B\n    class C\n    end\n  end\nend\n' > "$tmp/guard_relative_path/k/c.rb"
printf 'require "k/lib" unless defined?(Outer::A::B::C)\n' > "$tmp/guard_relative_path/k/guarded.rb"
printf '$LOAD_PATH.unshift __dir__\nclass Timer\n  def delay=(n); n + 1; end\nend\nmodule A\n  module B\n  end\nend\nmodule Outer\n  module A::B\n    autoload :C, "k/c"\n  end\nend\nrequire "k/guarded"\nclass Timer\n  alias_method :delay, :delay=\nend\np Timer.new.delay(10)\nrequire "k/lib"\n' > "$tmp/guard_relative_path/main.rb"
refused guard_relative_path "the alias reading reads the order of two files"

# --strict-require holds under the load graph: a feature no
# require names is not there (CRuby's NoMethodError for winsize, refused
# here), and one a require names is.
mkdir "$tmp/gate" "$tmp/gate_req"
printf 'p $stdout.winsize.class\n' > "$tmp/gate/main.rb"
printf 'require "io/console"\np $stdout.winsize.class\n' > "$tmp/gate_req/main.rb"
"$SPINEL" --strict-require "$tmp/gate/main.rb" -o "$tmp/gate/bin" >"$tmp/gate/out" 2>&1 &&
  fail "--strict-require: a feature no require names compiled"
grep -qF "winsize" "$tmp/gate/out" || { fail "--strict-require: refused without naming winsize"; sed -n 1,3p "$tmp/gate/out"; }
"$SPINEL" --strict-require "$tmp/gate_req/main.rb" -o "$tmp/gate_req/bin" >"$tmp/gate_req/out" 2>&1 ||
  { fail "--strict-require: a feature a require names did not compile"; sed -n 1,3p "$tmp/gate_req/out"; }

# a class-body call in a required file of a method a later file's
# reopening aliases: refused as in one file (CRuby runs the def, 3; the
# static alias would answer 19)
mkdir "$tmp/late_alias"
printf 'class A\n  def a = 3\n  def b = 19\n  p new.a\nend\n' > "$tmp/late_alias/lib.rb"
printf 'require_relative "lib"\nclass A\n  alias_method :a, :b\nend\np A.new.a\n' > "$tmp/late_alias/main.rb"
refused late_alias "is called in the class body before an alias rebinds it"

# A required file that only defines things costs nothing: no function, no
# load, and no Symbol for the def that ends it (its value is read by nothing).
mkdir "$tmp/lean"
printf 'class Shape\n  def initialize(side) = @side = side\nend\n' > "$tmp/lean/lib.rb"
printf 'require_relative "lib"\nputs 1\n' > "$tmp/lean/main.rb"
if "$SPINEL" -c "$tmp/lean/main.rb" -o "$tmp/lean/out.c" >/dev/null 2>&1; then
  ! grep -qE 'sp_file_[0-9]+_top|sp_Kernel_require|sp_sym_names' "$tmp/lean/out.c" ||
    fail "a file that only defines things costs C"
else
  fail "lean did not compile"
fi

# A file's loaded flag and function are declared ahead of every body, since a
# load may stand in a method or a proc defined before the file's own code.
mkdir "$tmp/decls"
printf 'puts "lib"\n' > "$tmp/decls/lib.rb"
printf 'def run = 1\nrequire_relative "lib"\np run\n' > "$tmp/decls/main.rb"
if "$SPINEL" -S --no-line-map "$tmp/decls/main.rb" > "$tmp/decls/out.c" 2>/dev/null; then
  awk '/sp_file_1_top\(void\);/ && !d { d = NR } /sp_run\(void\) \{/ && !r { r = NR } END { exit !(d && r && d < r) }' "$tmp/decls/out.c" ||
    fail "a file's function is declared after the method bodies"
else
  fail "decls did not compile"
fi

# A require of a file in another region that only defines things runs no code
# of the program's (lr_region_runs): the method a reopening after it
# redefines keeps its one version, with no version cell or entry function.
mkdir "$tmp/defsonly"
printf 'class Foo\n  def w = 7\nend\n' > "$tmp/defsonly/lib.rb"
printf 'class K; def v = 1; end\ndef probe = K.new.v\nrequire_relative "lib" if ARGV.size == 0\nclass K; def v = 2; end\nputs probe\nputs Foo.new.w\nrequire_relative "lib"\n' > "$tmp/defsonly/main.rb"
if "$SPINEL" -S --no-line-map "$tmp/defsonly/main.rb" > "$tmp/defsonly/out.c" 2>/dev/null; then
  ! grep -qE '__spinel_ver|sp_K_v_entry' "$tmp/defsonly/out.c" ||
    fail "a require of a file of another region that only defines things made a version cell"
else
  fail "defsonly did not compile"
fi
# (and the same program with a call in the file does: what the check looks for)
printf 'class Foo\n  def w = 7\nend\nputs probe\n' > "$tmp/defsonly/lib.rb"
if "$SPINEL" -S --no-line-map "$tmp/defsonly/main.rb" > "$tmp/defsonly/out.c" 2>/dev/null; then
  grep -qE '__spinel_ver' "$tmp/defsonly/out.c" && grep -q 'sp_K_v_entry' "$tmp/defsonly/out.c" ||
    fail "a require of a file of another region that calls a method made no version cell"
else
  fail "defsonly with a call did not compile"
fi

# A class whose body only declares has no object between its defs, whatever a
# `k.new` of an unknown class ran before it: no version cell. A hook the
# program adds by a computed name may make one there: the cell stays.
for t in plain_decl_beside_sends:0 plain_decl_computed_hook:1; do
  if "$SPINEL" -S --no-line-map "test/${t%:*}.rb" > "$tmp/plain_decl.c" 2>/dev/null; then
    n=0
    if grep -q '__spinel_ver' "$tmp/plain_decl.c"; then n=1; fi
    [ "$n" = "${t#*:}" ] || fail "${t%:*}: version cells $n, expected ${t#*:}"
  else
    fail "${t%:*} did not compile"
  fi
done

# The load record reports whether the program may load an unread file.
# The load, autoload and load-path nodes of the trees set this flag, as
# does an unresolved require. A word in a comment or a String leaves it
# clear.
unread_flag() {   # FILE UNREAD WHAT
  if "$SPINEL" --dump-load-record "$1" >"$tmp/record" 2>"$tmp/record.err"; then
    got=no
    if grep -qx 'unread files: possible' "$tmp/record"; then got=yes; fi
    [ "$got" = "$2" ] || fail "$3: unread files $got, expected $2"
  else
    fail "$3: no load record"
    sed -n '1,5p' "$tmp/record.err"
  fi
}
unread_flag test/load_word_in_text.rb no "load in a comment and in a String"
unread_flag test/load_word_called.rb yes "a call of load and the load path"
unread_form() {   # NAME UNREAD SOURCE
  printf '%bnil\n' "$3" > "$tmp/unread_$1.rb"
  unread_flag "$tmp/unread_$1.rb" "$2" "$1"
}
unread_form plain no ''
unread_form comment no '# autoload :X, "x"; $LOAD_PATH << "d"; $:; $"\n'
unread_form string no 'p "load $LOAD_PATH #$0 autoload $-I"\n'
unread_form defname no 'def reload_all = 1\ndef loader = 2\n'
unread_form call yes 'def load(x) = x\nload "x"\n'
unread_form method_call yes 'class K; def self.autoload(x) = x; end\nK.autoload "x"\n'
unread_form load_path yes '$LOAD_PATH << "d"\n'
unread_form colon yes 'p $:.size\n'
unread_form dash_i yes 'p $-I.size\n'
unread_form features yes 'p $LOADED_FEATURES.size\n'
unread_form quote yes 'p $".size\n'
unread_form interpolated yes 'p "#$:"\n'
unread_form missing_require yes 'begin; require "no_such_file_for_load_bit"; rescue LoadError; end\n'

# The same flag counts the require and require_relative calls of the trees
# against the ones resolved: a require word in a comment, a String, a Symbol,
# a hash key or a def name is no call and counts for nothing, a call of
# another receiver or of a file that is not there leaves the program read as
# one that may load an unread file, and one resolved does not.
unread_flag test/require_word_in_text.rb no "require in a comment, a String and a Symbol"
unread_flag test/require_word_missing.rb yes "a require of a missing file"
unread_form require_comment no '# require "foo"; require_relative "bar"; Kernel.require "baz"\n'
unread_form require_string no 'p "require \x27x\x27 require_relative"\n'
unread_form require_symbol no 'p :require, :require_relative\n'
unread_form require_key no 'p({ require: 1 })\n'
unread_form require_def no 'def require(x) = x\ndef require_all = 1\n'
unread_form require_resolved no 'require "tmpdir"\n'
unread_form require_receiver yes 'class K; def self.require(x) = x; end\nK.require "x"\n'

# A parse error in a required file is placed as `file:line` and an underline, the file from the current directory, and --emit-types
# writes it as a diagnostic. Under --strict-require (spin build) a require
# that no file answers is a compile-time refusal, not a run-time LoadError.
mkdir -p "$tmp/pe"
printf 'def helper(x)\n  x +\nend\n' > "$tmp/pe/pe_lib.rb"
printf 'require_relative "pe_lib"\nputs helper(1)\n' > "$tmp/pe/pe.rb"
sp_abs=$(cd "$(dirname "$SPINEL")" && pwd)/$(basename "$SPINEL")
(cd "$tmp/pe" && "$sp_abs" pe.rb --emit-types -o pe.json 2> pe.err; test $? -eq 1) || fail "a parse error in a required file exits 1"
grep -qx 'pe_lib.rb:3: syntax errors found' "$tmp/pe/pe.err" && grep -qx '> 3 | end' "$tmp/pe/pe.err" || { fail "a parse error in a required file is placed at file:line"; cat "$tmp/pe/pe.err"; }
grep -q '{"file":"pe_lib.rb","line":3,"col":0,' "$tmp/pe/pe.json" 2>/dev/null || fail "--emit-types writes a required file's parse error as a diagnostic"
printf 'require "no_such_gem_for_strict"\nputs 1\n' > "$tmp/pe/strict.rb"
if "$SPINEL" --strict-require "$tmp/pe/strict.rb" -o "$tmp/pe/strict" 2> "$tmp/pe/strict.err"; then
  fail "--strict-require compiled a require no file answers"
fi
grep -q "cannot load such file -- no_such_gem_for_strict" "$tmp/pe/strict.err" || fail "--strict-require names the missing file"

# A require of a package with a C extension in a branch that never runs
# (`if RUBY_ENGINE == "spinel" ... else require "sqlite3"`) loads nothing:
# the file no live require reaches is dropped, and its extension's classes
# with it.
printf 'if RUBY_ENGINE == "spinel"\n  puts "spinel"\nelse\n  require "sqlite3"\nend\n' > "$tmp/pe/dead_cext.rb"
"$SPINEL" "$tmp/pe/dead_cext.rb" -o "$tmp/pe/dead_cext" >/dev/null 2>"$tmp/pe/dead_cext.err" &&
  [ "$("$tmp/pe/dead_cext")" = spinel ] || { fail "a C extension required in a branch that never runs"; head -3 "$tmp/pe/dead_cext.err"; }

# Method-body alias / alias_method refuses targets that a method-body mixin
# or a later visibility-only mixin can change.
mkdir -p "$tmp/body_alias_refusals"
cat > "$tmp/body_alias_refusals/main.rb" <<'EOF'
class Base; def source = 1; end
module M; def source = 2; end
class C < Base
  def self.install; alias copied source; end
  def self.mix; include M; end
end
def run; C.install; p C.new.copied; C.mix; C.install; p C.new.copied; end
run
EOF
refused body_alias_refusals 'target must resolve to a single fixed method'

cat > "$tmp/body_alias_refusals/main.rb" <<'EOF'
module M; def source = 2; end
class C
  def source = 1
  def self.install; alias copied source; end
  def self.mix; prepend M; end
end
def run; C.install; p C.new.copied; C.mix; C.install; p C.new.copied; end
run
EOF
refused body_alias_refusals 'target must resolve to a single fixed method'

cat > "$tmp/body_alias_refusals/main.rb" <<'EOF'
class Object; def source = :object; end
module M; private :source; end
class C
  def source = :class
  def self.install; alias copied source; end
end
C.prepend M
C.install
p C.new.send(:copied)
EOF
refused body_alias_refusals 'target must resolve to a single fixed method'

cat > "$tmp/body_alias_refusals/main.rb" <<'EOF'
class Object; def source = :object; end
module N; private :source; end
module M; include N; end
class C
  def source = :class
  def self.install; alias copied source; end
end
C.prepend M
C.install
p C.new.send(:copied)
EOF
refused body_alias_refusals 'target must resolve to a single fixed method'

# A require of an absolute path loads the file it names, with its ".rb" or
# without, once however it is spelled; one that names no file is a LoadError.
d=$tmp/absolute; mkdir -p "$d"
echo 'puts "lib loaded"; X = 1' > "$d/lib.rb"
cat > "$d/main.rb" <<EOF
p require("$d/lib")
p require("$d/lib.rb")
p require("$d/../absolute/lib")
p require_relative("lib")
p X
begin
  require "$d/nope"
rescue LoadError => e
  puts e.message.sub("$d", "DIR")
end
EOF
printf '%s\n' 'lib loaded' true false false false 1 'cannot load such file -- DIR/nope' > "$d/want"
"$SPINEL" "$d/main.rb" -o "$d/bin" > "$d/err" 2>&1 && "$d/bin" > "$d/got" 2>&1 && cmp -s "$d/want" "$d/got" || { fail "a require of an absolute path"; cat "$d/err" "$d/got"; }

# A load path directory under `~` that has the file is not read as one named `~`: the load is refused where no
# directory ahead of it has the file, and compiled where one has.
d=$tmp/load_home; mkdir -p "$d/lib" "$d/empty" "$d/home/probe"
echo 'puts "lib"' > "$d/lib/leaf.rb"; echo 'puts "home"' > "$d/home/probe/leaf.rb"
home_load() {  # home_load WANT INCLUDE STATEMENTS
  printf '%s\n' "$3" 'load "leaf.rb"' > "$d/main.rb"; rm -f "$d/bin"
  if HOME="$d/home" "$SPINEL" ${2:+-I"$2"} "$d/main.rb" -o "$d/bin" > "$d/err" 2>&1; then got=$("$d/bin" 2>&1)
  elif [ $? -eq 1 ] && grep -qF 'the program changes $LOAD_PATH where the compiler does not follow it' "$d/err"; then got=refused
  else got=failed; fi
  [ "$got" = "$1" ] || { fail "a load with the home directory on the load path: $3"; echo "$got"; cat "$d/err"; }
}
lib='File.join(__dir__, "lib")' probe='File.expand_path("~/probe", __dir__)' empty='File.join(__dir__, "empty")'
home_load lib "" "\$LOAD_PATH.unshift($lib, $probe)"
home_load refused "" "\$LOAD_PATH.unshift($probe, $lib)"
home_load lib "" "\$LOAD_PATH.push($lib, $probe)"
home_load refused "" "\$LOAD_PATH.push($probe, $lib)"
home_load lib "" "\$LOAD_PATH.unshift($lib).push($probe)"
home_load refused "$d/lib" "\$LOAD_PATH.unshift($probe)
\$LOAD_PATH.unshift($empty)"
home_load lib "$d/lib" "\$LOAD_PATH.push($probe)"
ln -s "$d/lib" "$d/home/lk"; link='File.expand_path("~/lk", __dir__)'   # (the same file by another path)
home_load lib "" "\$LOAD_PATH.unshift($link, $lib)"
home_load lib "" "\$LOAD_PATH << $link
\$LOAD_PATH << $lib"
home_load lib "$d/lib" "\$LOAD_PATH.unshift($link)"
home_load lib "" "\$LOAD_PATH.unshift($link, $probe, $lib)"
home_load refused "" "\$LOAD_PATH.unshift($probe, $link, $lib)"
home_load ArgumentError "" "begin
  File.expand_path('~no_such_user', __dir__)
rescue ArgumentError => e
  puts e.class
  exit
end
\$LOAD_PATH.unshift($probe, File.expand_path('~no_such_user', __dir__))"
mkdir -p "$d/~/probe"; echo 'puts "named"' > "$d/~/probe/leaf.rb"   # (a directory named `~`, for which the home is not read)
named='File.join(__dir__, "~", "probe")'
home_load named "" "\$LOAD_PATH.unshift(File.expand_path($named, $probe))"
home_load named "" "\$LOAD_PATH.unshift($named)"
home_load refused "" "\$LOAD_PATH.unshift($probe)"

[ $ok -eq 1 ] && echo "load-graph-test: pass" || exit 1
