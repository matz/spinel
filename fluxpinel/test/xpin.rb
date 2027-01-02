# xpin.rb -- check the subcommands of xpin on the projects of test/xpin.
#
# Usage: ruby test/xpin.rb BIN [PREFIX SOURCE...]
#
# BIN is the directory of the commands xpin and ruby: the build directory
# of a checkout, or bin of an install. Each project is copied to a
# directory of its own, and the builds run with no ruby on PATH
# (test/noruby): the interpreter runs the tools of the build kit.
#
# With PREFIX and SOURCE (an install, and the directories that it came
# from), no command of a build names a file under a SOURCE, except under
# PREFIX.

require "fileutils"
require "open3"
require "tmpdir"

bin, prefix, *sources = ARGV.map { |d| File.expand_path(d) }
abort "usage: ruby test/xpin.rb BIN [PREFIX SOURCE...]" if bin.nil?
XPIN = File.join(bin, "xpin")
RUBY = File.join(bin, "ruby")
HERE = __dir__
# spin keeps the objects of the C code of a package in its cache. A cache
# of this run makes spin compile the C code in each run.
CACHE = Dir.mktmpdir
at_exit { FileUtils.rm_rf(CACHE) }
ENV_OF_RUN = { "RUBYLIB" => nil, "RUBYOPT" => nil, "XDG_CACHE_HOME" => CACHE,
               "PATH" => "#{File.join(HERE, 'noruby')}:#{ENV['PATH']}" }.freeze

def run(*cmd, dir:, input: "")
  Open3.capture3(ENV_OF_RUN, *cmd, chdir: dir, stdin_data: input)
end

# the options of IRB for a session on stdin: no file of the user, and the
# plain prompt
IRB_OPTIONS = %w[-- -f --nocolorize --nomultiline --nosingleline --simple-prompt].freeze

# Runs `xpin status` in dir until the block accepts its output and status,
# for limit seconds at most. It answers the last output, stderr and status.
def status_until(dir, limit)
  stop = Time.now + limit
  loop do
    out, err, st = run(XPIN, "status", dir: dir)
    return [out, err, st] if yield(out, st) || Time.now > stop
    sleep 0.5
  end
end

# a copy of a project of test/xpin, with the files of edits over it
def project(root, name, edits = {})
  dir = File.join(root, "#{name}-#{edits.hash.abs}")
  FileUtils.cp_r(File.join(HERE, "xpin", name), dir)
  edits.each do |file, text|
    text ? File.write(File.join(dir, file), text) : File.delete(File.join(dir, file))
  end
  dir
end

# the paths in the log of a build that are under a source of the install
def outside(log, prefix, sources)
  return [] if prefix.nil?
  log.scan(%r{/[^\s'"=,:;]+}).uniq.reject { |path| path.start_with?(prefix + "/") }
     .select { |path| sources.any? { |s| path.start_with?(s + "/") } }
end

# what `xpin run` tells when it starts the first build of a project
STARTS = "xpin: the project has no build yet: the interpreter runs the program, " \
         "and a build runs in the background (xpin status shows it)\n"

# Each method below is one section: the checks of one project, or of the
# projects that share one thing. The sections run at the same time, each in
# a thread, as a build takes most of the time and uses one processor. A
# section adds its checks to `checks`: the name, whether it passed, and the
# text to show when it did not.

# step 2: a class of native code, and a program that is the same in
# CRuby, in the interpreter and in the binary
def section_aot(checks, root, prefix, sources)
  dir = project(root, "aot")
  want, = Open3.capture2("ruby", "bin/app.rb", "x", "y", chdir: dir)
  out, err, st = run(RUBY, "bin/app.rb", "x", "y", dir: dir)
  checks << ["aot: the interpreter gives the output of CRuby", st.success? && out == want, out + err]
  # xpin check makes no binary
  out, err, st = run(XPIN, "check", dir: dir)
  head = "step 2: a native part (native_root = \"lib/aot.rb\")\nthe native part has 2 files:\n  lib/aot.rb\n  lib/tally.rb\n" \
         "spinel compiles each line of the native part\n"
  checks << ["check: the step, the files and no refusal",
             st.success? && err.empty? && out.start_with?(head) && out.match?(/^\d+ parameters or returns with no type /) &&
             !File.exist?(File.join(dir, "build/xpin/fluxpinel")), out + err]
  out, err, st = run(XPIN, "check", "--types", "lib/tally.rb", dir: dir)
  checks << ["check: --types lists each place of a file",
             st.success? && out.start_with?("lib/tally.rb has 1 file:\n") && out.include?("  lib/tally.rb:6:18: parameter `name` of `initialize`\n"),
             out + err]
  File.write(File.join(dir, "lib/odd.rb"), "class Odd\n  def run(x)\n    eval(\"1 + \#{x}\")\n  end\nend\n")
  out, err, st = run(XPIN, "check", "lib/odd.rb", dir: dir)
  checks << ["check: a place that spinel refuses",
             st.exitstatus == 1 && out.include?("spinel cannot compile 1 place:\n  lib/odd.rb:3: eval of a runtime string is not supported"),
             out + err]
  File.write(File.join(dir, "lib/odd.rb"), "class Odd\n  def broken(\nend\n")
  out, err, st = run(XPIN, "check", "lib/odd.rb", dir: dir)
  checks << ["check: a file that spinel does not read",
             st.exitstatus == 1 && out.start_with?("spinel does not read lib/odd.rb:\n") && out.include?("lib/odd.rb:3:"), out + err]
  File.delete(File.join(dir, "lib/odd.rb"))
  out, err, st = run(XPIN, "check", "--nope", dir: dir)
  checks << ["failure: an option that check does not have",
             st.exitstatus == 1 && err == "xpin: check has no option --nope (xpin check [--types] [FILE...])\n", out + err]
  out, err, st = run(XPIN, "check", "lib/nope.rb", dir: dir)
  checks << ["failure: a check of no file", st.exitstatus == 1 && err == "xpin: lib/nope.rb is not a file\n", out + err]
  out, err, st = run(XPIN, "build", dir: dir)
  checks << ["aot: xpin build, and no executable with no --executables",
             st.success? && out.empty? && err.include?("built build/xpin/fluxpinel in ") &&
             !File.exist?(File.join(dir, "build/xpin/bin")), out + err]
  build_err = err
  built = File.join(dir, "build/xpin/fluxpinel")
  out, err, st = run(XPIN, "run", "app", "--", "x", "y", dir: dir)
  checks << ["aot: xpin run runs the binary", st.success? && out == want && err.empty?, out + err]
  out, err, st = run(XPIN, "console", *IRB_OPTIONS, dir: dir, input: "Tally.instance_method(:total).source_location\n")
  checks << ["console: IRB runs in the binary, with the native class", st.success? && out.include?("=> nil\n") && err.empty?, out + err]
  File.write(File.join(dir, "bin/other.rb"), "puts :other\n")
  out, err, st = run(XPIN, "run", dir: dir)
  checks << ["failure: two programs and no name",
             st.exitstatus == 1 && err == "xpin: bin has more than one program (app, other): xpin run NAME\n", out + err]
  out, err, st = run(XPIN, "run", "nope", dir: dir)
  checks << ["failure: a name that is no program", st.exitstatus == 1 && err == "xpin: bin/nope.rb is not a file\n", out + err]
  File.delete(File.join(dir, "bin/other.rb"))
  out, err, st = run(built, "bin/app.rb", "x", "y", dir: dir)
  checks << ["aot: the binary gives the output of CRuby", st.success? && out == want, out + err]
  probe = 'p require_relative("lib/tally"), Tally.instance_method(:total).source_location'
  out, err, st = run(built, "-e", probe, dir: dir)
  checks << ["aot: Tally is native code in the binary", st.success? && out == "false\nnil\n", out + err]
  out, err, st = run(RUBY, "-e", probe, dir: dir)
  checks << ["aot: Tally is Ruby in the interpreter", st.success? && out.start_with?("true\n[\""), out + err]
  # A method with a keyword parameter is native code: the interpreter of
  # the binary gives the keywords of the call to the kernel.
  probe = 'p Tally.instance_method(:scaled).source_location; t = Tally.new("a"); p t.scaled(by: 3), t.rename(to: "b").name; ' \
          'p Label.new(text: "x").text; begin; t.scaled(nope: 1); rescue ArgumentError => e; puts e.message; end'
  out, err, st = run(built, "-e", probe, dir: dir)
  checks << ["keywords: a native method takes the keywords of the interpreter",
             st.success? && out == "nil\n0\n\"b\"\n\"<x>\"\nunknown keyword: :nope\n", out + err]
  # the fill: the interpreter of the binary runs the methods that the
  # table of the kernel does not have, which are the private ones and
  # those of the top level
  checks << ["fill: xpin build tells the count",
             build_err.include?("xpin: 3 methods of the native part run in the interpreter (xpin check lists them)\n"), build_err]
  probe = 'p Tally.instance_method(:words).source_location&.last, Tally.instance_method(:total).source_location'
  out, err, st = run(built, "-e", probe, dir: dir)
  checks << ["fill: a private method is Ruby in the binary", st.success? && out == "67\nnil\n", out + err]
  relabel = 't = Tally.new("a"); t.send(:relabel, "b"); p t.name'
  out, err, st = run(built, "-e", relabel, dir: dir)
  checks << ["fill: a write of an instance variable goes to the field", st.success? && out == "\"b\"\n", out + err]
  top = 'p tally_of(%w[a b a]).count("a"), Object.private_method_defined?(:tally_of), method(:tally_of).source_location&.last'
  out, err, st = run(built, "-e", top, dir: dir)
  checks << ["fill: a method of the top level is Ruby in the binary", st.success? && out == "2\ntrue\n89\n", out + err]
  out, err, st = run(XPIN, "check", dir: dir)
  list = "3 methods of the native part run in the interpreter:\n  Tally#words (lib/tally.rb:67)\n" \
         "  Tally#relabel (lib/tally.rb:71): it writes an instance variable, so a call raises for a value that does not fit the field\n" \
         "  Object#tally_of (lib/tally.rb:89)\n"
  checks << ["fill: xpin check lists the methods", st.success? && out.include?(list), out + err]
  record = File.read(File.join(dir, "build/xpin/built"))
  checks << ["aot: the record names the source files",
             %w[spin.toml lib/aot.rb lib/tally.rb].all? { |f| record.include?("source=#{dir}/#{f}\n") }, record]
  log = File.read(File.join(dir, "build/xpin/build.log"))
  found = outside(log, prefix, sources)
  checks << ["aot: the build reads no file of the sources of the install", found.empty?, found.first(5).join("\n")]
end

# step 4: a native program
def section_main(checks, root, _prefix, _sources)
  dir = project(root, "main")
  args = ["1 + 2", "App.twice(21)", "2**64"]
  want = "native main: 3\n1 + 2 => 3\nApp.twice(21) => 42\n2**64 => 18446744073709551616\n"
  out, err, st = run(XPIN, "check", "--types", dir: dir)
  checks << ["check: a native program, and an Integer with a type",
             st.success? && out.start_with?("step 4: a native program, which starts at App.main (native_root = \"lib/aot.rb\")\n" \
                                            "the native part has 1 file:\n  lib/aot.rb\n") &&
             out.include?("of Integer, which is a boxed value in a binary of xpin build:\n  lib/aot.rb:16:18: parameter `n` of `twice`\n") &&
             !out.include?("with no type"), out + err]
  out, err, st = run(XPIN, "run", "--", *args, dir: dir)
  checks << ["main: xpin run with no build starts at App.main in the interpreter",
             st.success? && out == want && err == STARTS, out + err]
  out, err, st = run(XPIN, "run", "app", dir: dir)
  checks << ["failure: a name for a native program",
             st.exitstatus == 1 && err == "xpin: the program starts at App.main and takes no name: xpin run -- ARG...\n", out + err]
  out, = status_until(dir, 180) { |o, _| o.start_with?("the native part is ") }
  checks << ["main: the build in the background completes", out.start_with?("the native part is up to date "), out]
  out, err, st = run(XPIN, "run", "--", *args, dir: dir)
  checks << ["main: xpin run starts the binary", st.success? && out == want && err.empty?, out + err]
  out, err, st = run(File.join(dir, "build/xpin/fluxpinel"), 'require "fluxpinel"; Fluxpinel.eval("6 * 7")', dir: dir)
  checks << ["main: a require of fluxpinel in the binary keeps the native functions",
             st.success? && out.end_with?(" => 42\n"), out + err]
end

# step 1: a package with C code and no native part of the project, then a
# native part that uses the package. The two projects name the package as
# ../pkg/gauge, and spin compiles its C code once in the cache, so they are
# one section.
def section_packages(checks, root, prefix, sources)
  FileUtils.cp_r(File.join(HERE, "xpin", "pkg"), File.join(root, "pkg"))
  dir = project(root, "deps")
  out, err, st = run(XPIN, "build", "--allow-native-build", dir: dir)
  checks << ["deps: xpin build", st.success? && out.empty? && !err.include?("spinel compiles"), out + err]
  built = File.join(dir, "build/xpin/fluxpinel")
  out, err, st = run(built, "bin/app.rb", dir: dir)
  checks << ["deps: the binary calls the C code of the package", st.success? && out == "16\ndeps=16\nfalse\n", out + err]
  out, err, st = run(RUBY, "-I", File.join(root, "pkg/gauge"), "bin/app.rb", dir: dir)
  checks << ["deps: the interpreter alone compiles the C code of the package",
             st.success? && out == "16\ndeps=16\nfalse\n", out + err]
  out, err, st = run(XPIN, "check", dir: dir)
  checks << ["check: a project with packages only",
             st.success? && out.start_with?("step 1: the project has packages, and no native part of its own\n" \
                                            "a package has C code: xpin build makes the interpreter with that code\n"), out + err]
  record = File.read(File.join(dir, "build/xpin/built"))
  checks << ["deps: the record has the flags of spin", record.match?(%r{^flags=--strict-require -I #{root}/pkg/gauge .*--link }), record]
  log = File.read(File.join(dir, "build/xpin/build.log"))
  found = outside(log, prefix, sources)
  checks << ["deps: the build reads no file of the sources of the install", found.empty?, found.first(5).join("\n")]

  # a native part that uses the package: the class of the package is
  # native code too, and the require of it in the program runs nothing
  dir = project(root, "depaot")
  # xpin run builds first: the interpreter alone does not have the C code
  out, err, st = run(XPIN, "run", dir: dir)
  first = "xpin: the project has no build yet: the build runs first " \
          "(a package has C code, which the interpreter alone does not have)\n"
  checks << ["depaot: xpin run builds first, and the native part and the program use the package",
             st.success? && out == "meter=15\napp=11\ntrue\ntrue\n" && err.start_with?(first), out + err]
  # the executable has the package inside: the require of it finds the
  # file in a directory of the binary
  out, err, st = run(XPIN, "build", "--executables", "--allow-native-build", dir: dir)
  built = File.join(dir, "build/xpin/bin/app")
  out, err, st = run(built, dir: root) if st.success?
  checks << ["depaot: the executable has the package inside",
             st.success? && out == "meter=15\napp=11\ntrue\ntrue\n" && err.empty?, out + err]
end

# a build in the background: xpin run does not wait for it
def section_background(checks, root, _prefix, _sources)
  dir = project(root, "aot", "note.txt" => "a project of its own for the build in the background\n")
  want, = Open3.capture2("ruby", "bin/app.rb", "x", "y", chdir: dir)
  out, err, st = run(XPIN, "status", dir: dir)
  checks << ["background: xpin status with no build", st.success? && out == "the project has no build\n", out + err]
  out, err, st = run(XPIN, "run", "--", "x", "y", dir: dir)
  checks << ["background: xpin run starts a build and runs the interpreter", st.success? && out == want && err == STARTS, out + err]
  out, = status_until(dir, 10) { |o, _| o.start_with?("a build runs now: ") }
  checks << ["background: xpin status shows the build", out.match?(/\Aa build runs now: .+, \d+\.\d s\n\z/), out]
  out, err, st = run(XPIN, "build", dir: dir)
  checks << ["background: one build at a time",
             st.exitstatus == 1 && err == "xpin: a build of the project runs now (xpin status shows it)\n", out + err]
  out, err, st = run(XPIN, "run", "--", "x", "y", dir: dir)
  checks << ["background: xpin run starts no second build",
             st.success? && out == want && err.end_with?("and a build runs now (xpin status shows it)\n"), out + err]
  # IRB in the interpreter, after the file of native_root: the class is Ruby there
  out, err, st = run(XPIN, "console", *IRB_OPTIONS, dir: dir, input: "Tally.instance_method(:total).source_location.nil?\n")
  checks << ["console: IRB runs in the interpreter while a build runs",
             st.success? && out.include?("=> false\n") &&
             err.end_with?("the interpreter runs IRB, and a build runs now (xpin status shows it)\n"), out + err]
  out, = status_until(dir, 180) { |o, _| !o.start_with?("a build runs now: ") }
  checks << ["background: the build completes", out.start_with?("the native part is up to date (the last build: "), out]
  out, err, st = run(XPIN, "run", "--", "x", "y", dir: dir)
  checks << ["background: xpin run runs the binary of the build", st.success? && out == want && err.empty?, out + err]
  later = Time.now + 5
  File.utime(later, later, File.join(dir, "lib/tally.rb"))
  out, err, st = run(XPIN, "run", "--", "x", "y", dir: dir)
  newer = "xpin: lib/tally.rb is newer than the last build: the interpreter runs the program, " \
          "and a build runs in the background (xpin status shows it)\n"
  checks << ["background: xpin run sees a newer file", st.success? && out == want && err == newer, out + err]
  status_until(dir, 10) { |o, _| o.start_with?("a build runs now: ") }
  out, = status_until(dir, 180) { |o, _| !o.start_with?("a build runs now: ") }
  # the file is 5 seconds newer than the start of the build
  checks << ["background: the second build completes", out.start_with?("the native part is old: lib/tally.rb is newer "), out]
end

# a build in the background that fails: no build again for the same files
def section_failed(checks, root, _prefix, _sources)
  good = File.read(File.join(HERE, "xpin/aot/lib/tally.rb"))
  dir = project(root, "aot", "lib/tally.rb" => "class Tally\n  def broken(\nend\n", "bin/app.rb" => "puts :ok\n")
  out, err, st = run(XPIN, "run", dir: dir)
  checks << ["failed: xpin run starts the build", st.success? && out == "ok\n" && err == STARTS, out + err]
  out, _, st = status_until(dir, 60) { |o, _| !o.start_with?("a build runs now: ") && o != "the project has no build\n" }
  checks << ["failed: xpin status shows the end of the log",
             st.exitstatus == 1 && out.start_with?("the last build failed. The end of build/xpin/build.log:\n") && out.include?("tally.rb"),
             out]
  out, err, st = run(XPIN, "run", dir: dir)
  checks << ["failed: xpin run starts no build for the same files",
             st.success? && out == "ok\n" && err.end_with?("The last build failed (xpin status shows why)\n"), out + err]
  File.write(File.join(dir, "lib/tally.rb"), good)
  later = Time.now + 5
  File.utime(later, later, File.join(dir, "lib/tally.rb"))
  # on_stale = "build": the run builds first, and notice = "off" stops
  # the line that tells so
  File.write(File.join(dir, "spin.toml"), "on_stale = \"build\"\nnotice = \"off\"\n", mode: "a")
  out, err, st = run(XPIN, "run", dir: dir)
  checks << ["failed: xpin run builds first with on_stale = build, after a change",
             st.success? && out == "ok\n" && err.include?("built build/xpin/fluxpinel in ") && !err.include?("the build runs first"),
             out + err]
  out, _, st = run(XPIN, "status", dir: dir)
  checks << ["failed: a build that completes clears the failure", st.success? && out.start_with?("the native part is "), out]
end

# the failures: status 1, one message, no binary
def section_failures(checks, root, _prefix, _sources)
  toml ="[package]\nname = \"t\"\n\n[fluxpinel]\n"
  [
    ["no spin.toml", { "spin.toml" => nil }, /\Axpin: no spin\.toml in /],
    ["no native_root", { "spin.toml" => toml }, /spin\.toml: \[fluxpinel\] has no native_root/],
    ["the name aot, which is not a setting", { "spin.toml" => toml + "aot = \"lib/aot.rb\"\n" },
     /spin\.toml:5: \[fluxpinel\] has no setting aot \(the settings: native_root, main, on_stale, notice\)/],
    ["a setting that is not one", { "spin.toml" => toml + "native_root = \"lib/aot.rb\"\nkernel = \"x\"\n" },
     /spin\.toml:6: \[fluxpinel\] has no setting kernel \(the settings: native_root, main, on_stale, notice\)/],
    ["a value that is not a string", { "spin.toml" => toml + "native_root = [\"lib/aot.rb\"]\n" },
     /spin\.toml:5: the value of native_root is not a string/],
    ["a native_root that is not a file", { "spin.toml" => toml + "native_root = \"lib/nope.rb\"\n" },
     /native_root names lib\/nope\.rb, which is not a file/],
    ["a main that is not a method", { "spin.toml" => toml + "native_root = \"lib/aot.rb\"\nmain = \"main\"\n" },
     /main is not a method of a class or a module/],
    ["a file that spinel refuses", { "lib/tally.rb" => "class Tally\n  def broken(\nend\n" },
     /\Axpin: spin reads the packages\nxpin: spinel compiles lib\/aot\.rb\nxpin: the build failed\. The end of build\/xpin\/build\.log:\n.*tally\.rb/m]
  ].each do |what, edits, message|
    dir = project(root, "aot", edits)
    out, err, st = run(XPIN, "build", dir: dir)
    ok = st.exitstatus == 1 && out.empty? && err.match?(message) && !File.exist?(File.join(dir, "build/xpin/fluxpinel"))
    checks << ["failure: #{what}", ok, out + err]
  end
  out, err, st = run(XPIN, "build", "x", dir: root)
  checks << ["failure: an argument",
             st.exitstatus == 1 && err == "xpin: build takes --allow-native-build and --executables, and no other argument\n", out + err]
end

# xpin build --executables: each bin/NAME.rb has an executable, with the
# files of the program inside and the native part. An executable runs
# after the project is gone, and it reads a script of the machine at each
# run.
def section_executables(checks, root, _prefix, _sources)
  # (a copy of its own: the section of main has the copy with no edit)
  out, err, st = run(XPIN, "build", "--executables", dir: project(root, "main", "note" => "a copy\n"))
  checks << ["failure: --executables in a project with main",
             st.exitstatus == 1 && err.end_with?("spin.toml: main makes the binary the program, so the project has no --executables\n"),
             out + err]
  out, err, st = run(XPIN, "build", "--executables", dir: project(root, "aot", "bin/app.rb" => nil))
  checks << ["failure: --executables in a project with no program",
             st.exitstatus == 1 && err == "xpin: --executables needs a program: the project has no bin/NAME.rb\n", out + err]
  dir = project(root, "executables")
  args = ["b a b c", "plug/query.rb"]
  FileUtils.mkdir_p(File.join(dir, "plug"))
  File.write(File.join(dir, "plug/query.rb"), "p [:script, COUNT.total, COUNT.top]\n")
  want, = Open3.capture2("ruby", "bin/wordcount.rb", *args, chdir: dir)
  want_total, = Open3.capture2("ruby", "-I", ".", "bin/total.rb", "x", "y", chdir: dir)
  # an executable of an earlier build, whose program is not there now
  FileUtils.mkdir_p(File.join(dir, "build/xpin/bin"))
  File.write(File.join(dir, "build/xpin/bin/old"), "")
  out, err, st = run(XPIN, "build", "--executables", dir: dir)
  checks << ["executables: the build tells each executable, and removes one with no program",
             st.success? && !File.exist?(File.join(dir, "build/xpin/bin/old")) &&
             err.include?("xpin: the C compiler makes build/xpin/bin/total, with bin/total.rb inside\n") &&
             err.include?("xpin: the C compiler makes build/xpin/bin/wordcount, with bin/wordcount.rb inside\n") &&
             err.match?(%r{^xpin: built build/xpin/fluxpinel, build/xpin/bin/total, build/xpin/bin/wordcount in [\d.]+ s$}),
             out + err]
  out, err, st = run(File.join(dir, "build/xpin/fluxpinel"), "bin/wordcount.rb", *args, dir: dir)
  checks << ["executables: the binary of the project runs a program as a file", st.success? && out == want && err.empty?, out + err]
  # a build that fails at an executable leaves each output of the build
  # before it
  outputs = %w[fluxpinel built bin/total bin/wordcount].map { |f| File.join(dir, "build/xpin", f) }
  before = outputs.map { |f| File.file?(f) && [File.stat(f).ino, File.stat(f).mtime] }
  File.write(File.join(dir, "bin/aa.rb"), "def broken(\nend\n")
  out, err, st = run(XPIN, "build", "--executables", dir: dir)
  checks << ["failure: a build that fails at an executable leaves the outputs of the build before it",
             st.exitstatus == 1 && err.include?("xpin: the C compiler makes build/xpin/bin/aa, with bin/aa.rb inside\n") &&
             before.all? && outputs.map { |f| File.file?(f) && [File.stat(f).ino, File.stat(f).mtime] } == before &&
             !File.exist?(File.join(dir, "build/xpin/bin/aa")), out + err]
  File.delete(File.join(dir, "bin/aa.rb"))
  away = File.join(root, "executables-away")
  FileUtils.mkdir_p(File.join(away, "plug"))
  %w[wordcount total].each do |name|
    built = File.join(dir, "build/xpin/bin", name)
    FileUtils.mv(built, File.join(away, name)) if File.file?(built)
  end
  FileUtils.cp(File.join(dir, "plug/query.rb"), File.join(away, "plug/query.rb"))
  FileUtils.rm_rf(dir)
  # the keyword parameter and the private method of the native class run
  # from the source in the executable
  out, err, st = run(File.join(away, "wordcount"), *args, dir: away)
  checks << ["executables: an executable gives the output of CRuby after the project is gone",
             st.success? && out == want && err.empty?, out + err]
  out, err, st = run(File.join(away, "total"), "x", "y", dir: away)
  checks << ["executables: the second program has an executable of its own",
             st.success? && out == want_total && err.empty?, out + err]
  File.write(File.join(away, "plug/query.rb"), "p [:script, COUNT.top(n: 3)]\n")
  out, err, st = run(File.join(away, "wordcount"), *args, dir: away)
  checks << ["executables: a change of the script takes effect with no build",
             st.success? && out.lines.last == "[:script, [\"b\", \"a\", \"c\"]]\n" && err.empty?, out + err]
  out, err, st = run(File.join(away, "wordcount"), "--irb", dir: away)
  checks << ["executables: an executable has no option, each argument is in ARGV",
             st.success? && out == "1 words\n[\"--irb\"]\n[\"bin/wordcount.rb\", true, 1]\n" && err.empty?, out + err]
  # each file of the program is below bin, and the program requires one
  # from the directory of the project, which is above them
  dir = project(root, "below")
  out, err, st = run(XPIN, "build", "--executables", dir: dir)
  out, err, st = run(File.join(dir, "build/xpin/bin/app"), dir: root) if st.success?
  checks << ["executables: a require from the directory of the project, above each file of the program",
             st.success? && out == "meter=6\ntrue\n" && err.empty?, out + err]
end

# xpin init and xpin add, which the spin of the kit does, and IRB for a
# project with no setting. No build runs here.
def section_commands(checks, root, _prefix, _sources)
  top = File.join(root, "commands")
  dir = File.join(top, "project")
  FileUtils.mkdir_p(dir)
  FileUtils.cp_r(File.join(HERE, "xpin", "pkg"), File.join(top, "pkg"))
  out, err, st = run(XPIN, "add", "gauge", dir: dir)
  checks << ["failure: xpin add with no spin.toml",
             st.exitstatus == 1 && err == "xpin: no spin.toml in #{dir} (xpin init writes one)\n", out + err]
  out, err, st = run(XPIN, "init", dir: dir)
  toml = File.file?(File.join(dir, "spin.toml")) ? File.read(File.join(dir, "spin.toml")) : ""
  checks << ["init: xpin init writes spin.toml with the settings as comments",
             st.success? && out == "wrote spin.toml\n" && toml.include?("\n# [fluxpinel]\n# native_root = \"lib/native.rb\""), out + err + toml]
  out, err, st = run(XPIN, "init", dir: dir)
  checks << ["failure: xpin init with a spin.toml", st.exitstatus == 1 && err == "xpin: #{dir}/spin.toml is there already\n", out + err]
  out, err, st = run(XPIN, "check", dir: dir)
  checks << ["init: the project has no setting", st.success? && out.start_with?("step 0: the project has no setting"), out + err]
  out, err, st = run(XPIN, "console", *IRB_OPTIONS, dir: dir, input: "1 + 2\n")
  checks << ["console: IRB of a project with no setting", st.success? && out.include?("=> 3\n") && err.empty?, out + err]
  out, err, st = run(XPIN, "console", "x", dir: dir)
  checks << ["failure: a name for xpin console",
             st.exitstatus == 1 && err == "xpin: console takes no name: xpin console [-- ARG...]\n", out + err]
  out, err, st = run(XPIN, "add", dir: dir)
  checks << ["failure: xpin add with no name",
             st.exitstatus == 1 && err == "xpin: add takes the name of a package: xpin add NAME [OPTION...]\n", out + err]
  out, err, st = run(XPIN, "add", "gauge", "--path", "../pkg/gauge", dir: dir)
  toml = File.read(File.join(dir, "spin.toml"))
  checks << ["add: xpin add puts the package in [dependencies]",
             st.success? && out.include?("added gauge\n") && toml.include?("\n[dependencies]\ngauge = { path = \"../pkg/gauge\" }\n"),
             out + err + toml]
  out, err, st = run(XPIN, "check", dir: dir)
  checks << ["add: the project has a package with C code",
             st.success? && out.start_with?("step 1: the project has packages, and no native part of its own\n" \
                                            "a package has C code: "), out + err]
end

# the usage of `xpin compile`, as a failure of the command shows it
COMPILE_USAGE = "(xpin compile [--select [--dry-run] [--rewritten DIR] [--ext-class A,B]] [--with-irb] FILE [-o OUT])"

# Builds bin/NAME.rb of the project in dir with `xpin compile`, then moves
# the binary to a directory of its own. It answers the path of the binary,
# stderr and the status of the compile.
def compile_to(root, dir, name)
  _, err, st = run(XPIN, "compile", "bin/#{name}.rb", "-o", name, dir: dir)
  away = File.join(root, "compiled-#{name}")
  FileUtils.mkdir_p(away)
  FileUtils.mv(File.join(dir, name), away) if File.file?(File.join(dir, name))
  [File.join(away, name), err, st]
end

# xpin compile: a program that spinel refuses is a binary with the
# interpreter and the files of the program, and a program that spinel
# compiles is a binary of spinel alone. Each binary runs after the project
# is gone.
def section_compile(checks, root, _prefix, _sources)
  dir = project(root, "compile")
  args = ["Ruby", "1 + 2", "[3, 4].sum",
          "Class.new { alias_method :add, :define_singleton_method }.new.tap { |x| x.add(:two) { 2 } }.two"]
  want, = Open3.capture2("ruby", "bin/calc.rb", *args, chdir: dir)
  want_plain, = Open3.capture2("ruby", "bin/plain.rb", "x", chdir: dir)
  out, err, st = run(XPIN, "compile", dir: dir)
  checks << ["failure: xpin compile with no file",
             st.exitstatus == 1 && err == "xpin: compile takes one file #{COMPILE_USAGE}\n", out + err]
  out, err, st = run(XPIN, "compile", "bin/calc.rb", "-o", dir: dir)
  checks << ["failure: -o with no name",
             st.exitstatus == 1 && err == "xpin: -o needs the name of the binary #{COMPILE_USAGE}\n", out + err]
  out, err, st = run(XPIN, "compile", "--nope", "bin/calc.rb", dir: dir)
  checks << ["failure: an option that compile does not have",
             st.exitstatus == 1 && err == "xpin: compile has no option --nope #{COMPILE_USAGE}\n", out + err]
  out, err, st = run(XPIN, "compile", "bin/nope.rb", dir: dir)
  checks << ["failure: a compile of no file", st.exitstatus == 1 && err == "xpin: bin/nope.rb is not a file\n", out + err]
  File.write(File.join(dir, "bin/bad.rb"), "def broken(\nend\n")
  out, err, st = run(XPIN, "compile", "bin/bad.rb", dir: dir)
  checks << ["failure: a file that spinel does not read",
             st.exitstatus == 1 && err.include?("bin/bad.rb:2: syntax error found\n") &&
             err.end_with?("xpin: spinel failed on bin/bad.rb\n") && !File.exist?(File.join(dir, "bad")), out + err]
  File.delete(File.join(dir, "bin/bad.rb"))
  # a file with no .rb has the name of its binary
  File.write(File.join(dir, "tool"), "puts 1\n")
  out, err, st = run(XPIN, "compile", "tool", dir: dir)
  checks << ["failure: a binary with the name of the Ruby file",
             st.exitstatus == 1 && err == "xpin: tool is the Ruby file itself: give the binary another name with -o\n" &&
             File.read(File.join(dir, "tool")) == "puts 1\n", out + err]
  File.delete(File.join(dir, "tool"))
  source = File.read(File.join(dir, "bin/plain.rb"))
  out, err, st = run(XPIN, "compile", "bin/plain.rb", "-o", "bin/../bin/plain.rb", dir: dir)
  checks << ["failure: -o with the path of the Ruby file",
             st.exitstatus == 1 && err.start_with?("xpin: bin/../bin/plain.rb is the Ruby file itself: ") &&
             File.read(File.join(dir, "bin/plain.rb")) == source, out + err]
  # link/.. is bin for the system, and the directory of the project for
  # File.expand_path
  FileUtils.mkdir_p(File.join(dir, "bin/sub"))
  File.symlink("bin/sub", File.join(dir, "link"))
  out, err, st = run(XPIN, "compile", "bin/plain.rb", "-o", "link/../plain.rb", dir: dir)
  checks << ["failure: -o with a .. after a link to a directory",
             st.exitstatus == 1 && err.start_with?("xpin: link/../plain.rb is the Ruby file itself: ") &&
             File.read(File.join(dir, "bin/plain.rb")) == source, out + err]
  File.delete(File.join(dir, "link"))
  Dir.rmdir(File.join(dir, "bin/sub"))
  plain, err, st = compile_to(root, dir, "plain")
  checks << ["compile: spinel compiles the program, and the command adds no line",
             st.success? && err == "bin/plain.rb -> plain\n", err]
  calc, err, st = compile_to(root, dir, "calc")
  # spinel compiles the eval to a raise, with a warning: such a place is
  # one that spinel refuses (select/refusals.rb)
  head = "xpin: lib/formula.rb:2: eval is not supported\n" \
         "xpin: spinel does not compile that place, so the interpreter goes in the binary\n" \
         "xpin: built calc with the interpreter in "
  checks << ["compile: the place that spinel refuses, and the notice of the interpreter",
             st.success? && err.start_with?(head) && err.lines.size == 3, err]
  out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/calc.rb", dir: dir)
  told = head.lines.first(2).join + "xpin: the interpreter runs all of the program: no rule for lib/formula.rb:2: eval is not supported\n"
  checks << ["compile: --select has no choice for a place that spinel compiles to a raise and that has no rule",
             st.success? && out == told && err.empty?, out + err]
  fallback = "h = { a: 1 }; h.find(-> { h[:b] = 2 }) { false }"
  out, err, st = run(calc, "Ruby", fallback, dir: File.dirname(calc))
  checks << ["compile: a find fallback adds a Hash key", st.success? && out.lines.include?("#{fallback} = 2\n") && err.empty?, out + err]
  # the same warning with another name: the program passes by the place,
  # and the binary of spinel alone is right
  File.write(File.join(dir, "bin/passed.rb"), "def never(flag)\n  return 1 unless flag\n  local_variables\nend\np never(false)\n")
  passed, err, st = compile_to(root, dir, "passed")
  warned = "spinel: bin/passed.rb:3: warning: Kernel#local_variables is not supported " \
           "(raises NotImplementedError when reached)\nbin/passed.rb -> passed\n"
  checks << ["compile: a raise of spinel with another name is a warning, and spinel makes the binary",
             st.success? && err == warned, err]
  stop = "Thread.new { Thread.exit; :later }.value.nil?"
  out, err, st = run(calc, "Ruby", stop, dir: File.dirname(calc))
  checks << ["compile: Thread.exit ends the calling thread", st.success? && out.lines.include?("#{stop} = true\n") && err.empty?, out + err]
  out, err, st = run(passed, dir: File.dirname(passed))
  checks << ["compile: the binary of that program gives its output", st.success? && out == "1\n" && err.empty?, out + err]
  FileUtils.rm_rf(dir)
  copy = "class Copy; def dup = super; end; Copy.new.dup { raise }.class == Copy"
  out, err, st = run(calc, "Ruby", copy, dir: File.dirname(calc))
  checks << ["compile: super forwards a block to Object#dup",
             st.success? && out.lines.include?("#{copy} = true\n") && err.empty?, out + err]
  out, err, st = run(plain, "x", dir: File.dirname(plain))
  checks << ["compile: the binary of spinel gives the output of CRuby", st.success? && out == want_plain && err.empty?, out + err]
  expr = 'begin; "f".freeze << "x"; rescue FrozenError => e; e.backtrace_locations.first.label != "String#<<"; end'
  out, err, st = run(calc, "Ruby", expr, dir: File.dirname(calc))
  checks << ["compile: a direct String append has no builtin frame",
             st.success? && out.lines.include?("#{expr} = true\n") && err.empty?, out + err]
  out, err, st = run(calc, *args, dir: File.dirname(calc))
  checks << ["compile: the binary with the interpreter gives the output of CRuby", st.success? && out == want && err.empty?, out + err]
  expr = 'class Labels < Hash; def default(key) = key.to_s; end; Labels.new[:missing] == "missing"'
  out, err, st = run(calc, "Ruby", expr, dir: File.dirname(calc))
  checks << ["compile: a Hash subclass answers default for a missing key",
             st.success? && out.lines.include?("#{expr} = true\n") && err.empty?, out + err]
  writer = "require 'ostruct'; OpenStruct.new(a: 1).respond_to?(:a=)"
  out, err, st = run(calc, "Ruby", writer, dir: File.dirname(calc))
  checks << ["compile: OpenStruct reports the writer of a member",
             st.success? && out.lines.include?("#{writer} = true\n") && err.empty?, out + err]
  expr = '[(2**63 - 1).succ, (2**63 - 1).next, (-2**63).pred] == [2**63, 2**63, -2**63 - 1]'
  out, err, st = run(calc, "Ruby", expr, dir: File.dirname(calc))
  checks << ["compile: Integer steps promote at the int64 endpoints",
             st.success? && out.lines.include?("#{expr} = true\n") && err.empty?, out + err]
  out, err, st = run(calc, "--irb", "2", dir: File.dirname(calc))
  checks << ["compile: the binary has no option, each argument is in ARGV",
             st.success? && out.start_with?("hello, --irb\n2 = 2\n{\"args\":2}\n") && err.empty?, out + err]
  endpoints = "[(1...2.5).exclude_end?, (1..Float::INFINITY).max]"
  out, err, st = run(calc, "Ruby", endpoints, dir: File.dirname(calc))
  checks << ["compile: a Range keeps the Float end and its exclusion",
             st.success? && out.lines.include?("#{endpoints} = [true, Infinity]\n") && err.empty?, out + err]
end

# xpin compile: the binary with the interpreter reads the libraries and
# the files of the program from the binary, and a file that only an `eval`
# uses is in it. A path that the program gets when it runs is a file of
# the machine.
def section_compile_reads(checks, root, _prefix, _sources)
  # a copy of its own, with where.rb as its one program
  dir = project(root, "compile", "bin/calc.rb" => nil, "bin/plain.rb" => nil, "lib/formula.rb" => nil)
  want_scope, = Open3.capture2("ruby", "bin/scope.rb", "x", chdir: dir)
  where, err, st = compile_to(root, dir, "where")
  checks << ["compile: a program with a library", st.success?, err]
  # spinel compiles `binding` to a raise, with a warning and no count
  scope, err, st = compile_to(root, dir, "scope")
  head = "xpin: bin/scope.rb:5: binding is not supported\n" \
         "xpin: spinel does not compile that place, so the interpreter goes in the binary\n"
  checks << ["compile: a place that spinel compiles to a raise", st.success? && err.start_with?(head), err]
  FileUtils.rm_rf(dir)
  out, err, st = run(scope, "x", dir: File.dirname(scope))
  checks << ["compile: the binary of that program gives the output of CRuby", st.success? && out == want_scope && err.empty?, out + err]
  File.write(File.join(File.dirname(where), "convert.rb"), <<~CODE)
    class Count
      def respond_to_missing?(name, priv = false) = name == :to_int
      def method_missing(name, *) = name == :to_int ? 2 : super
    end
    p [1, 2, 3].first(Count.new)
  CODE
  out, err, st = run(where, "convert.rb", dir: File.dirname(where))
  checks << ["compile: implicit to_int by method_missing", st.success? && out.lines.last == "[1, 2]\n" && err.empty?, out + err]
  out, err, st = run(where, dir: File.dirname(where))
  checks << ["compile: each file that the binary reads is in the binary",
             st.success? && out == "\"/@fluxpinel/app/bin\"\n[]\n[]\n\"hello, 1\"\n" && err.empty?, out + err]
  File.write(File.join(File.dirname(where), "lines.rb"), 'p File.readlines("/@fluxpinel/app/lib/greet.rb", mode: "rb").first.encoding == Encoding::BINARY')
  out, err, st = run(where, "lines.rb", dir: File.dirname(where))
  checks << ["compile: binary lines from an embedded file", st.success? && out.lines.last == "true\n" && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("RUBYLIB" => "/nope"), where, chdir: File.dirname(where))
  checks << ["compile: the binary does not read RUBYLIB", st.success? && out.lines[1] == "[]\n", out + err]
  # a script of the machine, with a file next to it: no build between the
  # two runs
  plug = File.join(File.dirname(where), "plug")
  FileUtils.mkdir_p(plug)
  File.write(File.join(plug, "cmp.rb"), "class Item; include Comparable; def <=>(other) = super; end\np Item.new == 1\n")
  out, err, st = run(where, "plug/cmp.rb", dir: File.dirname(where))
  checks << ["compile: Comparable equality through super", st.success? && out.end_with?("false\n") && err.empty?, out + err]
  File.write(File.join(plug, "stream.rb"), <<~CODE)
    require "stringio"
    stream = StringIO.new(Marshal.dump(3) + "tail")
    p [Marshal.load(stream), stream.read]
  CODE
  out, err, st = run(where, "plug/stream.rb", dir: File.dirname(where))
  checks << ["compile: Marshal.load reads one record", st.success? && out.lines.last.chomp == '[3, "tail"]' && err.empty?, out + err]
  File.write(File.join(plug, "part.rb"), "PART = 2\n")
  File.write(File.join(plug, "query.rb"), "require_relative \"part\"\np [:query, 1, PART]\n")
  File.write(File.join(plug, "dump.rb"), <<~CODE)
    class Token
      def _dump(limit) = "sample"
      def self._load(data) = data.upcase
    end
    puts Marshal.load(Marshal.dump(Token.new))
  CODE
  out, err, st = run(where, "plug/dump.rb", dir: File.dirname(where))
  checks << ["compile: _dump and _load in a loaded class", st.success? && out.lines.last == "SAMPLE\n" && err.empty?, out + err]
  File.write(File.join(plug, "udp.rb"), <<~CODE)
    require "socket"
    socket = UDPSocket.new
    socket.bind("127.0.0.1", 0)
    socket.send("ping", 0, "127.0.0.1", socket.addr[1])
    puts socket.recvfrom(4).first
    socket.close
  CODE
  out, err, st = run(where, "plug/udp.rb", dir: File.dirname(where))
  checks << ["compile: receive a datagram", st.success? && out.lines.last == "ping\n" && err.empty?, out + err]
  File.write(File.join(plug, "address.rb"), <<~CODE)
    require "socket"
    address = Addrinfo.getaddrinfo("127.0.0.1", 80, nil, :STREAM).first
    puts Addrinfo.new(address.to_sockaddr).ip_port
  CODE
  out, err, st = run(where, "plug/address.rb", dir: File.dirname(where))
  checks << ["compile: resolve and unpack an address", st.success? && out.lines.last == "80\n" && err.empty?, out + err]
  File.write(File.join(plug, "tcp.rb"), <<~CODE)
    require "socket"
    server = TCPServer.new("127.0.0.1", 0)
    client = Socket.tcp("127.0.0.1", server.addr[1], connect_timeout: 2) { |socket| socket }
    p client.closed?
    server.close
  CODE
  out, err, st = run(where, "plug/tcp.rb", dir: File.dirname(where))
  checks << ["compile: Socket.tcp closes after the block", st.success? && out.lines.last == "true\n" && err.empty?, out + err]
  out, err, st = run(where, "plug/query.rb", dir: File.dirname(where))
  checks << ["compile: the binary reads a file of the machine that the program loads when it runs",
             st.success? && out.lines.last == "[:query, 1, 2]\n" && err.empty?, out + err]
  File.write(File.join(plug, "key.rb"), "class Key; def value = hash; end\np Key.new.value.class\n")
  out, err, st = run(where, "plug/key.rb", dir: File.dirname(where))
  checks << ["compile: a bare hash on self", st.success? && out.end_with?("Integer\n") && err.empty?, out + err]
  File.write(File.join(plug, "query.rb"), "p [:query, 2]\n")
  File.write(File.join(plug, "fd.rb"), <<~CODE)
    r, w = IO.pipe
    begin
      File.new(r.fileno, "w")
    rescue Errno::EINVAL
      w.write("still open")
      w.close
      puts r.read
    end
  CODE
  out, err, st = run(where, "plug/fd.rb", dir: File.dirname(where))
  checks << ["compile: a refused mode leaves the pipe open", st.success? && out.lines.last == "still open\n" && err.empty?, out + err]
  out, err, st = run(where, File.join(plug, "query.rb"), dir: File.dirname(where))
  checks << ["compile: a change of that file takes effect with no build",
             st.success? && out.lines.last == "[:query, 2]\n" && err.empty?, out + err]
  File.write(File.join(plug, "format.rb"), "f = method(:format)\nmodule Kernel; remove_method :format; end\nputs f.call('%03d', 7)\n")
  out, err, st = run(where, "plug/format.rb", dir: File.dirname(where))
  checks << ["compile: a saved Kernel method survives removal", st.success? && out.end_with?("007\n") && err.empty?, out + err]
end

# xpin compile: which lines of spinel are refused places. A warning is not
# one, and a syntax error that spinel finds after the parse is the failure
# of the command. The name of a file can have a colon and a `=`, and it
# can be the name of the binary with .tmp: the link writes over no file.
def section_compile_places(checks, root, _prefix, _sources)
  odd = "bin/a:b=c.tmp"
  text = "# frozen_string_literal: false\nputs eval(ARGV[0])\n"
  again = "n = 0\nbegin\n  n += 1\n  raise \"again\" if n < 2\nrescue\n  begin\n    nil\n  ensure\n    retry\n  end\nend\np n\n"
  # spinel warns of the first line, and refuses the second line
  dir = project(root, "compile", odd => text, "bin/again.rb" => again)
  out, err, st = run(XPIN, "compile", "bin/again.rb", dir: dir)
  checks << ["failure: a syntax error that spinel tells with its place",
             st.exitstatus == 1 && err == "spinel: bin/again.rb:9: Invalid retry (SyntaxError)\n" \
                                          "xpin: spinel failed on bin/again.rb\n" && !File.exist?(File.join(dir, "again")),
             out + err]
  refused = "xpin: #{odd}:2: unsupported eval of a runtime string is not supported by AOT compilation " \
            "(define the code statically)\n" \
            "xpin: spinel does not compile that place, so the interpreter goes in the binary\n"
  _, err, st = run(XPIN, "compile", odd, "-o", "nope/odd", dir: dir)
  checks << ["failure: a binary in a directory that is not there",
             st.exitstatus == 1 && err == refused + "xpin: cannot write the binary nope/odd: No such file or directory\n", err]
  binary = odd.delete_suffix(".tmp")
  before = Dir.children(File.join(dir, "bin")).sort
  _, err, st = run(XPIN, "compile", odd, "-o", binary, dir: dir)
  checks << ["compile: a warning of spinel is not a refused place, in a file with : and = in its name",
             st.success? && err.start_with?(refused + "xpin: built #{binary} with the interpreter in ") &&
             err.lines.size == 3, err]
  unique = "class List < Array; end; List.new([1, 3, 2]).uniq! { |i| i % 2 }"
  values, errors, status = run(File.join(dir, binary), unique + ".inspect", dir: dir)
  checks << ["compile: Array subclass inherits uniq! with a block",
             status.success? && values == "[1, 2]\n" && errors.empty?, values + errors]
  checks << ["compile: the Ruby file with the name of the binary and .tmp stays, and the binary is the one new file",
             File.read(File.join(dir, odd)) == text &&
             Dir.children(File.join(dir, "bin")).sort == (before + [File.basename(binary)]).sort,
             Dir.children(File.join(dir, "bin")).sort.inspect]
  code = "Thread.new { Fiber.new { Thread.current.kill }.resume; :later }.value.nil?"
  out, err, st = run(File.join(dir, binary), code, dir: dir)
  checks << ["compile: a thread ends inside a fiber", st.success? && out == "true\n" && err.empty?, out + err]
  probe = 'ErrorHighlight.spot(NameError.new("missing")).nil?'
  out, err, st = run(File.join(dir, binary), probe, dir: dir)
  checks << ["compile: ErrorHighlight loads in the binary", st.success? && out == "true\n" && err.empty?, out + err]
  out, err, st = run(File.join(dir, binary), "1 + 2", dir: dir)
  checks << ["compile: the binary of that file runs", st.success? && out == "3\n" && err.empty?, out + err]
  body = "define_singleton_method(:answer, -> { 42 }); answer"
  out, err, st = run(File.join(dir, binary), body, dir: dir)
  checks << ["compile: define_singleton_method on self takes a Proc", st.success? && out == "42\n" && err.empty?, out + err]
  trace = <<~'RUBY'
    def twice(n) = n * 2
    seen = []
    TracePoint.new(:return) { |tp| seen << tp.return_value if tp.method_id == :twice }.enable { twice(5) }
    seen
  RUBY
  out, err, st = run(File.join(dir, binary), trace, dir: dir)
  checks << ["compile: TracePoint sees a method return in eval", st.success? && out == "10\n" && err.empty?, out + err]
end

# xpin compile --with-irb: the binary with the interpreter has IRB too.
# It runs the program as a binary with no IRB does. With --irb, it loads
# the program and opens IRB, and each file of IRB is in the binary. The
# option does not take a program that spinel compiles.
def section_compile_irb(checks, root, _prefix, _sources)
  # the main file has no .rb in its name, and its top level reads
  # TOPLEVEL_BINDING: --irb loads the file by its path as it is, after the
  # constant is there
  shell = "require_relative \"../lib/greet\"\nrequire_relative \"../lib/formula\"\nTOP = TOPLEVEL_BINDING\n\n" \
          "if __FILE__ == $0\n  puts Greet.hello(ARGV.first || \"world\")\n  puts Formula.value(ARGV[1] || \"1\")\nend\n"
  dir = project(root, "compile", "bin/shell" => shell)
  want, = Open3.capture2("ruby", "bin/shell", "Ruby", "6 * 7", chdir: dir)
  out, err, st = run(XPIN, "compile", "--with-irb", "bin/plain.rb", dir: dir)
  checks << ["failure: --with-irb for a program that spinel compiles",
             st.exitstatus == 1 && !File.exist?(File.join(dir, "plain")) &&
             err == "xpin: spinel compiles bin/plain.rb with no interpreter, and IRB needs the interpreter: " \
                    "--with-irb takes a program that spinel refuses\n", out + err]
  _, err, st = run(XPIN, "compile", "bin/shell", "--with-irb", "-o", "shell", dir: dir)
  away = File.join(root, "compiled-shell")
  FileUtils.mkdir_p(away)
  FileUtils.mv(File.join(dir, "shell"), away) if File.file?(File.join(dir, "shell"))
  binary = File.join(away, "shell")
  checks << ["compile: --with-irb makes the binary with the interpreter and IRB",
             st.success? && err.lines.last.start_with?("xpin: built shell with the interpreter and IRB in "), err]
  FileUtils.rm_rf(dir)
  expr = 'IO.popen("cat", "r+") { |io| io.write("hello"); io.close_write; io.read }'
  out, err, st = run(binary, "Ruby", expr, dir: away)
  checks << ["compile: read and write a child pipe", st.success? && out == "hello, Ruby\nhello\n" && err.empty?, out + err]
  reversed = "class ::Time; def <=>(other) = other.to_i <=> to_i; end; [Time.at(1), Time.at(2)].min.to_i"
  out, err, st = run(binary, "Ruby", reversed, dir: away)
  checks << ["compile: min calls a reopened Time comparison", st.success? && out == "hello, Ruby\n2\n" && err.empty?, out + err]
  expr = 'ENV["GEM_HOME"] = "/some/where"; Gem.dir'
  out, err, st = run(binary, "Ruby", expr, dir: away)
  checks << ["compile: Gem.dir reads GEM_HOME", st.success? && out == "hello, Ruby\n/some/where\n" && err.empty?, out + err]
  expr = 'require "socket"; BasicSocket.do_not_reverse_lookup && Socket.ip_address_list.all?(Addrinfo)'
  out, err, st = run(binary, "Ruby", expr, dir: away)
  checks << ["compile: socket addresses and the lookup default", st.success? && out == "hello, Ruby\ntrue\n" && err.empty?, out + err]
  FileUtils.mkdir_p(File.join(away, "specifications"))
  File.write(File.join(away, "specifications/fxdemo-1.0.gemspec"), "# gem\n# stub: fxdemo 1.0 ruby lib\n")
  expr = 'begin; gem("fxdemo"); rescue LoadError; :missing; end'
  env = ENV_OF_RUN.merge("GEM_HOME" => away, "GEM_PATH" => away)
  out, err, st = Open3.capture3(env, binary, "Ruby", expr, chdir: away)
  checks << ["compile: gem ignores host specifications", st.success? && out == "hello, Ruby\nmissing\n" && err.empty?, out + err]
  expr = 'Ractor[:answer] = 42; Ractor.main[:answer]'
  out, err, st = run(binary, "Ruby", expr, dir: away)
  checks << ["compile: the main Ractor shares locals", st.success? && out == "hello, Ruby\n42\n" && err.empty?, out + err]
  out, err, st = run(binary, "Ruby", "6 * 7", dir: away)
  checks << ["compile: the binary with IRB runs the program, with the output of CRuby", st.success? && out == want && err.empty?, out + err]
  out, err, st = run(binary, "Ruby", "Process.warmup", dir: away)
  checks << ["compile: Process.warmup in the binary", st.success? && out == "hello, Ruby\ntrue\n" && err.empty?, out + err]
  out, err, st = run(binary, "Ruby", "2", "--irb", dir: away)
  checks << ["compile: --irb is an option as the first argument only", st.success? && out == "hello, Ruby\n2\n" && err.empty?, out + err]
  query = "class Items < Enumerator; def extra = 1; end; Items.new {}.respond_to?(:extra)"
  out, err, st = run(binary, "Ruby", query, dir: away)
  checks << ["compile: respond_to? sees an Enumerator subclass method", st.success? && out == "hello, Ruby\ntrue\n" && err.empty?, out + err]
  input = "Greet.hello(\"irb\")\nFormula.value(\"6 * 7\")\n$0\nTOP.equal?(TOPLEVEL_BINDING)\n" \
          "($LOAD_PATH + $LOADED_FEATURES).reject { |f| f.start_with?(\"/@fluxpinel/\") }\n"
  out, err, st = run(binary, "--irb", *IRB_OPTIONS.drop(1), dir: away, input: input)
  checks << ["compile: --irb opens IRB with the program loaded and not run, and reads each file from the binary",
             st.success? && err.empty? && !out.include?("hello, world") &&
             ["=> \"hello, irb\"\n", "=> 42\n", "=> \"irb\"\n", "=> true\n", "=> []\n"].all? { |line| out.include?(line) },
             out + err]
  out, err, st = run(binary, "Ruby", 'require "random/formatter"; Random.hex(3).size', dir: away)
  checks << ["compile: the binary includes random/formatter", st.success? && out == "hello, Ruby\n6\n" && err.empty?, out + err]
end

# xpin compile of a program with a gem of RubyGems (gems.rb): the command
# finds the gem as the interpreter does, and spinel takes its directory. A
# gem with an autoload of a path of the run time makes a binary in which
# the interpreter runs all of the program, with each file of the gems in
# the table. With --select, the interpreter runs the autoload and the
# reads of its constants only. GEM_HOME names the gems of
# test/xpin/gems/rubygems.
def section_compile_gems(checks, root, _prefix, _sources)
  dir = project(root, "gems")
  home = File.join(dir, "rubygems")
  libs = %w[datagem-1.2.0 plaingem-2.0.0].flat_map { |g| ["-I", File.join(home, "gems", g, "lib")] }
  env = ENV_OF_RUN.merge("GEM_HOME" => home, "GEM_PATH" => nil)
  away = File.join(root, "compiled-gems")
  FileUtils.mkdir_p(away)
  want, = Open3.capture2("ruby", *libs, "bin/report.rb", chdir: dir)
  all = "xpin: the interpreter runs all of the program\n"
  gems = File.join(File.realpath(home), "gems")
  told = "xpin: #{gems}/datagem-1.2.0/lib/datagem.rb:6: the gem reads its own place on the disk (__dir__)\n#{all}"
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/report.rb", "-o", "report", chdir: dir)
  built = st.success? && err.start_with?(told) && err.lines.last.start_with?("xpin: built report with the interpreter in ")
  checks << ["gems: a gem that needs its files makes the binary with the interpreter", built, err]
  FileUtils.mv(File.join(dir, "report"), away) if File.file?(File.join(dir, "report"))
  # bundler/setup in a binary reads no Gemfile, so a missing one is no error
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/bundled.rb", "-o", "bundled", chdir: dir)
  out, err, st = Open3.capture3(env.merge("BUNDLE_GEMFILE" => "/nope/Gemfile"), "./bundled", chdir: dir) if st.success?
  checks << ["gems: bundler/setup in a binary reads no Gemfile", st.success? && out == want, out.to_s + err]
  # where there is a lock, one line tells that the binary does not read it
  File.write(File.join(dir, "Gemfile"), "")
  File.write(File.join(dir, "Gemfile.lock"), "")
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/bundled.rb", chdir: dir)
  line = "xpin: the binary does not read #{File.join(File.realpath(dir), 'Gemfile.lock')}: it takes the newest versions of the gems\n"
  other, = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/report.rb", chdir: dir)
  checks << ["gems: compile of a program with bundler/setup beside a lock says that it does not read it",
             st.success? && out.lines.count(line) == 1 && !other.include?("does not read"), out + err + other]
  # bundler/setup in compiled code (no interpreter), with --select and a lock
  plain, = Open3.capture2("ruby", *libs, "bin/plain.rb", "21", chdir: dir)
  _, err, st = Open3.capture3(env, XPIN, "compile", "--select", "bin/bundled_plain.rb", "-o", "bundled_plain_select", chdir: dir)
  checks << ["gems: --select compiles a program with bundler/setup beside a lock with no interpreter",
             st.success? && err.lines.count(line) == 1 && !err.include?("interpreter"), err]
  FileUtils.mv(File.join(dir, "bundled_plain_select"), away) if File.file?(File.join(dir, "bundled_plain_select"))
  FileUtils.rm_f([File.join(dir, "Gemfile"), File.join(dir, "Gemfile.lock")])
  # bundler/setup in compiled code (no interpreter), with no lock
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/bundled_plain.rb", "-o", "bundled_plain", chdir: dir)
  checks << ["gems: spinel alone compiles a program with bundler/setup",
             st.success? && !err.include?("interpreter") && !err.include?("cannot load"), err]
  FileUtils.mv(File.join(dir, "bundled_plain"), away) if File.file?(File.join(dir, "bundled_plain"))
  # bundler/setup in compiled code of a --select binary with the interpreter
  _, err, st = Open3.capture3(env, XPIN, "compile", "--select", "bin/bundled.rb", "-o", "bundled_select", chdir: dir)
  out, err, st = Open3.capture3(env.merge("BUNDLE_GEMFILE" => "/nope/Gemfile"), "./bundled_select", chdir: dir) if st.success?
  checks << ["gems: bundler/setup in compiled code of a --select binary runs", st.success? && out == want && err.empty?, out.to_s + err]
  # Bundler.require in compiled code raises NoMethodError
  File.write(File.join(dir, "bin/bundled_err.rb"), "require \"bundler/setup\"\nBundler.require(:default)\n")
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/bundled_err.rb", "-o", "bundled_err", chdir: dir)
  out, err, st = Open3.capture3(env, "./bundled_err", chdir: dir) if st.success?
  checks << ["gems: Bundler.require in compiled code raises NoMethodError for Bundler.require",
             !st.success? && err.include?("undefined method 'require' for module Bundler: Fluxpinel does not have Bundler.require"),
             out.to_s + err]
  FileUtils.rm_f([File.join(dir, "bin/bundled_err.rb"), File.join(dir, "bundled_err")])
  # bundler/setup.rb in compiled code (no interpreter) and in an interpreter binary
  File.write(File.join(dir, "bin/bundled_rb.rb"), "p require(\"bundler/setup.rb\"), require(\"bundler/setup\")\n")
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/bundled_rb.rb", "-o", "bundled_rb", chdir: dir)
  out, err, st = Open3.capture3(env.merge("BUNDLE_GEMFILE" => "/nope/Gemfile"), "./bundled_rb", chdir: dir) if st.success?
  checks << ["gems: bundler/setup.rb in compiled code runs and deduplicates",
             st.success? && out == "true\nfalse\n" && err.empty?, out.to_s + err]
  File.write(File.join(dir, "bin/bundled_rb_interp.rb"),
             "p require(\"bundler/setup.rb\"), require(\"bundler/setup\")\nrequire \"datagem\"\np Datagem.report\n")
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/bundled_rb_interp.rb", "-o", "bundled_rb_interp", chdir: dir)
  out, err, st = Open3.capture3(env.merge("BUNDLE_GEMFILE" => "/nope/Gemfile"), "./bundled_rb_interp", chdir: dir) if st.success?
  checks << ["gems: bundler/setup.rb in a binary with the interpreter runs and deduplicates",
             st.success? && out == "true\nfalse\n#{want}" && err.empty?, out.to_s + err]
  # and Bundler.require in such a binary raises NoMethodError too
  File.write(File.join(dir, "bin/bundled_req_interp.rb"),
             "require \"bundler/setup\"\nrequire \"datagem\"\nbegin\n  Bundler.require\nrescue NoMethodError => e\n  p e.name\nend\n")
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/bundled_req_interp.rb", "-o", "bundled_req_interp", chdir: dir)
  interpreted = err.include?("with the interpreter in ")
  out, err, st = Open3.capture3(env, "./bundled_req_interp", chdir: dir) if st.success?
  checks << ["gems: Bundler.require in a binary with the interpreter raises NoMethodError",
             interpreted && st.success? && out == ":require\n", out.to_s + err]
  FileUtils.rm_f(%w[bin/bundled_rb.rb bundled_rb bin/bundled_rb_interp.rb bundled_rb_interp
                    bin/bundled_req_interp.rb bundled_req_interp].map { |f| File.join(dir, f) })
  # Fluxpinel's bundler/setup stub comes before an installed bundler gem
  fake_bundler = File.join(home, "gems", "bundler-9.9.9", "lib", "bundler")
  FileUtils.mkdir_p(fake_bundler)
  File.write(File.join(fake_bundler, "setup.rb"), "raise \"shadowed\"\n")
  File.write(File.join(fake_bundler, "extra.rb"), "BUNDLER_EXTRA = \"extra\"\n")
  File.write(File.join(dir, "bin/bundled_shadow.rb"), "require \"bundler/setup\"\nrequire \"bundler/extra\"\nputs BUNDLER_EXTRA\n")
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/bundled_shadow.rb", "-o", "bundled_shadow", chdir: dir)
  out, err, st = Open3.capture3(env, "./bundled_shadow", chdir: dir) if st.success?
  checks << ["gems: bundler/setup stub precedes an installed bundler gem in compiled code",
             st.success? && out == "extra\n" && err.empty?, out.to_s + err]
  FileUtils.rm_rf(File.join(home, "gems", "bundler-9.9.9"))
  FileUtils.rm_f([File.join(dir, "bin/bundled_shadow.rb"), File.join(dir, "bundled_shadow")])
  # --select with such a gem: the interpreter runs the autoload and the
  # reads of its constants, and the compiled part reads its own place as
  # a path of this machine
  datagem = "rubygems/gems/datagem-1.2.0/lib/datagem.rb"
  machine = "the compiled part reads such a path as a path of this machine"
  chosen = "xpin: #{datagem}:7: the interpreter runs the autoload\n" \
           "xpin: #{datagem}:23: the interpreter runs the read of Alpha::NAME\n" \
           "xpin: #{datagem}:23: the interpreter runs the read of Beta::NAME\n" \
           "xpin: #{datagem}:6: the gem reads its own place on the disk (__dir__)\n" \
           "xpin: #{machine} (5 places of the gems)\n" \
           "xpin: spinel compiles the rest of the program, and the binary has the interpreter for those 3 places\n"
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/report.rb", chdir: dir)
  checks << ["gems: --select gives the interpreter an autoload of a path of the run, and the reads of its constants",
             st.success? && out == chosen && err.empty? && !File.exist?(File.join(dir, "report")), out + err]
  # a gem that spinel compiles, with a read of a data file by __dir__
  words = "xpin: rubygems/gems/wordgem-0.1.0/lib/wordgem.rb:4: the gem reads its own place on the disk (__dir__)\n" \
          "xpin: #{machine} (1 place of the gems)\n" \
          "xpin: spinel compiles bin/words.rb, and the binary has no interpreter\n"
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/words.rb", chdir: dir)
  checks << ["gems: --select tells a read of the place of a file in a gem that spinel compiles",
             st.success? && out == words && err.empty?, out + err]
  # a constant of the program with a value from a constant of the
  # autoload: spinel does not keep it, and the choice ends
  kept = "xpin: the interpreter runs all of the program: #{gems}/chaingem-1.0.0/lib/chaingem.rb:9: " \
         "spinel does not keep the constant GREETING, as it does not know the type of its value\n"
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/chain.rb", chdir: dir)
  checks << ["gems: --select has no choice for a constant with a value from a constant of an autoload",
             st.success? && out == kept && err.empty?, out + err]
  # a class of an autoload is one of the interpreter alone: a read of it
  # in a compiled file ends the choice. spinel warns of neither read.
  alone = "Base is a class or a module of a file that the interpreter loads, and the compiled part does not use it\n"
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/sup.rb", chdir: dir)
  checks << ["gems: --select has no choice for a class under a class of an autoload",
             st.success? && err.empty? &&
             out == "xpin: the interpreter runs all of the program: #{File.join(dir, 'bin/sup.rb')}:5: #{alone}",
             out + err]
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/made.rb", chdir: dir)
  checks << ["gems: --select has no choice for a new of a class of an autoload",
             st.success? && err.empty? &&
             out == "xpin: the interpreter runs all of the program: #{File.join(dir, 'bin/made.rb')}:12: #{alone}",
             out + err]
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/point.rb", chdir: dir)
  checks << ["gems: --select has no choice for a class that a file of an autoload makes with Struct.new",
             st.success? && err.empty? &&
             out == "xpin: the interpreter runs all of the program: #{File.join(dir, 'bin/point.rb')}:5: #{alone.sub('Base', 'Point')}",
             out + err]
  # the binary of such a choice reads the files of the autoload from the
  # directory of the gem
  auto, = Open3.capture2("ruby", "-I", File.join(home, "gems", "autogem-1.0.0", "lib"), "bin/auto.rb", "you", chdir: dir)
  _, err, st = Open3.capture3(env, XPIN, "compile", "--select", "bin/auto.rb", "-o", "auto", chdir: dir)
  checks << ["gems: --select makes the binary with the interpreter for an autoload and the reads of its constants",
             st.success? && err.include?("autogem.rb:10: the interpreter runs the autoload\n") &&
             err.include?("autogem.rb:13: the interpreter runs the read of Words::HELLO\n") &&
             err.lines.last.start_with?("xpin: built auto with the interpreter for those 3 places in "),
             err]
  out, err, st = run(File.join(dir, "auto"), "you", dir: dir)
  checks << ["gems: that binary reads a constant of an autoload, with the output of CRuby",
             st.success? && out == auto && auto == "hello, you\nBYE\n!\n" && err.empty?, out + err]
  # a gem with an autoload of a literal path, and a file that a
  # require_relative reads before the autoload fires: the gem that reads
  # its own place keeps the interpreter, and the gems in the table
  autoload, = Open3.capture2("ruby", "-I", File.join(home, "gems", "autoloadgem-1.0.0", "lib"), *libs,
                             "bin/autoload.rb", chdir: dir)
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/autoload.rb", "-o", "autoload", chdir: dir)
  checks << ["gems: compile keeps a gem whose literal autoload file a require_relative reads first",
             st.success? && err.include?("datagem.rb:6: the gem reads its own place on the disk (__dir__)\n") &&
             err.lines.last.start_with?("xpin: built autoload with the interpreter in "), err]
  FileUtils.mv(File.join(dir, "autoload"), away) if File.file?(File.join(dir, "autoload"))
  # The table of the methods has all classes, so spinel also compiles a
  # public method that the program does not call. With no rule for its
  # refusal, the choice ends, and the command tells the classes around
  # the places for the interpreter: spinel compiles the program with the
  # table of those.
  names = "Tablegem,Tablegem::Words"
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "bin/table.rb", chdir: dir)
  checks << ["gems: --select tells the classes of a table with which spinel compiles the program",
             st.success? && err.empty? && out.lines.size == 2 &&
             out.lines[0].start_with?("xpin: the interpreter runs all of the program: no rule for ") &&
             out.lines[0].include?("tablegem.rb:23: ") &&
             out.lines[1] == "xpin: spinel compiles the program when the interpreter calls the methods of some classes " \
                             "only: --ext-class #{names} names the classes around the places for the interpreter\n",
             out + err]
  table, = Open3.capture2("ruby", "-I", File.join(home, "gems", "tablegem-1.0.0", "lib"), "bin/table.rb", "you", chdir: dir)
  _, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--ext-class", names, "bin/table.rb", "-o", "table",
                              chdir: dir)
  checks << ["gems: --select --ext-class makes the binary with a table of those classes only",
             st.success? && err.include?("xpin: the interpreter calls the methods of these classes only: " \
                                         "Tablegem, Tablegem::Words\n") &&
             err.lines.last.start_with?("xpin: built table with the interpreter for those 2 places in "),
             err]
  out, err, st = run(File.join(dir, "table"), "you", dir: dir)
  checks << ["gems: that binary gives the output of CRuby",
             st.success? && out == table && table == "hello, you\n***\n" && err.empty?, out + err]
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "--ext-class", "Tablegem::Nope",
                                "bin/table.rb", chdir: dir)
  checks << ["gems: --select --ext-class has no choice for a class that the program does not have",
             st.success? && err.empty? &&
             out == "xpin: the interpreter runs all of the program: --ext-class `Tablegem::Nope` does not name a class " \
                    "of the program\n",
             out + err]
  _, err, st = Open3.capture3(env, XPIN, "compile", "--ext-class", "Tablegem", "bin/table.rb", chdir: dir)
  checks << ["gems: --ext-class goes with --select",
             !st.success? && err.start_with?("xpin: --ext-class goes with --select "), err]
  _, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--ext-class", "tablegem", "bin/table.rb", chdir: dir)
  checks << ["gems: --ext-class takes the names of classes",
             !st.success? && err.start_with?("xpin: --ext-class needs the names of classes, as A,B::C "), err]
  _, err, st = Open3.capture3(env, XPIN, "compile", "bin/plain.rb", "-o", "plain", chdir: dir)
  checks << ["gems: spinel alone compiles a program whose gem it compiles", st.success? && !err.include?("interpreter"), err]
  FileUtils.mv(File.join(dir, "plain"), away) if File.file?(File.join(dir, "plain"))
  # --select with a gem: spinel compiles the files of the gems too, and
  # the interpreter runs the place that spinel refuses in a gem
  plugs = %w[plaingem-2.0.0 loadgem-1.0.0].flat_map { |g| ["-I", File.join(home, "gems", g, "lib")] }
  plug, = Open3.capture2("ruby", *plugs, "bin/plug.rb", "21", chdir: dir)
  place = "xpin: rubygems/gems/loadgem-1.0.0/lib/loadgem.rb:8: the interpreter runs the load\n"
  rest = "xpin: spinel compiles the rest of the program, and the binary has the interpreter for that place\n"
  out, err, st = Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", "--rewritten", "kept", "bin/plug.rb", chdir: dir)
  staged = File.join(dir, "kept/.gems/loadgem-1.0.0/lib/loadgem.rb")
  checks << ["gems: --select takes a place in a file of a gem",
             st.success? && out == place + rest && err.empty? && File.file?(staged) && !File.symlink?(staged) &&
             File.read(staged).include?("(::Fluxpinel.load(path); true)") &&
             File.symlink?(File.join(dir, "kept/.gems/plaingem-2.0.0/lib/plaingem.rb")),
             out + err]
  _, err, st = Open3.capture3(env, XPIN, "compile", "--select", "bin/plug.rb", "-o", "plug", chdir: dir)
  checks << ["gems: --select makes the binary with the interpreter for that place",
             st.success? && err.start_with?(place) && err.lines.last.start_with?("xpin: built plug with the interpreter for that place in "),
             err]
  # the file of plugins/ is at its path; the gems are not on the machine
  FileUtils.rm_rf(home)
  out, err, st = run(File.join(dir, "plug"), "21", dir: dir)
  checks << ["gems: the binary of --select has the gems in its native part, with the output of CRuby",
             st.success? && out == plug && plug == "twice: 6\ntrue\n42\n" && err.empty?, out + err]
  # the binaries run with no file of the gems on the machine
  FileUtils.rm_rf(dir)
  out, err, st = run(File.join(away, "autoload"), dir: away)
  checks << ["gems: the binary reads the autoload file of the table before the autoload fires",
             st.success? && out == autoload && autoload == "1\n" && err.empty?, out + err]
  out, err, st = run(File.join(away, "report"), dir: away)
  checks << ["gems: the binary reads each file of the gems from its table, with the output of CRuby",
             st.success? && out == want && want == "[\"alpha\", \"beta\", 42, [\"one\", \"two\", \"three\"], [\"alpha.rb\", \"beta.rb\"]]\n" && err.empty?,
             out + err]
  out, err, st = run(File.join(away, "plain"), "21", dir: away)
  checks << ["gems: the binary of spinel alone has the gem, with the output of CRuby",
             st.success? && out == plain && plain == "42\n" && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("BUNDLE_GEMFILE" => "/nope/Gemfile"),
                                File.join(away, "bundled_plain"), "21", chdir: away)
  checks << ["gems: the binary of spinel alone with bundler/setup runs with no interpreter",
             st.success? && out == plain && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("BUNDLE_GEMFILE" => "/nope/Gemfile"),
                                File.join(away, "bundled_plain_select"), "21", chdir: away)
  checks << ["gems: the binary of --select with bundler/setup beside a lock runs with no interpreter",
             st.success? && out == plain && err.empty?, out + err]
end

# xpin compile --select: the interpreter runs the places that spinel
# refuses, and spinel compiles the rest. The program is the same under
# CRuby, as the binary, and as the files that spinel compiled under CRuby
# with kernel/fluxpinel_cruby.rb. A program with a place that has no rule
# is the binary of a compile with no --select.
def section_select(checks, root, _prefix, _sources)
  dir = project(root, "select")
  args = %w[sum count]
  want, = Open3.capture2("ruby", "bin/plug.rb", *args, chdir: dir)
  want_wrap, = Open3.capture2("ruby", "bin/wrap.rb", "plugins/sum.rb", chdir: dir)
  out, err, st = run(XPIN, "compile", "--rewritten", "kept", "bin/plug.rb", dir: dir)
  checks << ["failure: --rewritten with no --select",
             st.exitstatus == 1 && err == "xpin: --rewritten goes with --select #{COMPILE_USAGE}\n", out + err]
  out, err, st = run(XPIN, "compile", "--select", "--rewritten", dir: dir)
  checks << ["failure: --rewritten with no name",
             st.exitstatus == 1 && err == "xpin: --rewritten needs the name of a directory #{COMPILE_USAGE}\n", out + err]
  out, err, st = run(XPIN, "compile", "--select", "--rewritten", "lib", "bin/plug.rb", dir: dir)
  checks << ["failure: --rewritten with a directory that is there",
             st.exitstatus == 1 && err == "xpin: lib is there: --rewritten takes the name of a new directory\n", out + err]
  out, err, st = run(XPIN, "compile", "--select", "--with-irb", "bin/plug.rb", dir: dir)
  checks << ["failure: --select with --with-irb",
             st.exitstatus == 1 && err == "xpin: compile takes --select or --with-irb, and not the two #{COMPILE_USAGE}\n", out + err]
  out, err, st = run(XPIN, "compile", "--dry-run", "bin/plug.rb", dir: dir)
  checks << ["failure: --dry-run with no --select",
             st.exitstatus == 1 && err == "xpin: --dry-run goes with --select #{COMPILE_USAGE}\n", out + err]
  out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/plug.rb", "-o", "plug", dir: dir)
  checks << ["failure: --dry-run with -o",
             st.exitstatus == 1 && err == "xpin: --dry-run makes no binary, and takes no -o #{COMPILE_USAGE}\n", out + err]
  files = %w[bin/plug.rb lib/counter.rb lib/deep.rb lib/host.rb lib/words.rb]
  before = files.map { |f| File.read(File.join(dir, f)) }
  # --dry-run: the lines of the choice on stdout, and no binary
  entries = Dir.children(dir).sort
  out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/plug.rb", dir: dir)
  told = [12, 13, 17].map { |n| "xpin: bin/plug.rb:#{n}: the interpreter runs the load\n" }.join +
         "xpin: lib/deep.rb:7: the interpreter runs the load\n" \
         "xpin: spinel compiles the rest of the program, and the binary has the interpreter for those 4 places\n"
  checks << ["select: --dry-run tells each place that the interpreter runs", st.success? && out == told && err.empty?, out + err]
  out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/wrap.rb", dir: dir)
  told = "xpin: bin/wrap.rb:5: a second argument or a block is not compiled\n" \
         "xpin: spinel does not compile that place, so the interpreter goes in the binary\n" \
         "xpin: the interpreter runs all of the program: bin/wrap.rb:5: a load with 2 arguments\n"
  checks << ["select: --dry-run tells the reason of a place with no rule", st.success? && out == told && err.empty?, out + err]
  out, err, st = run(XPIN, "compile", "--select", "--dry-run", "lib/words.rb", dir: dir)
  checks << ["select: --dry-run on a program that spinel compiles",
             st.success? && out == "xpin: spinel compiles lib/words.rb, and the binary has no interpreter\n" && err.empty?, out + err]
  # bin/big.rb: spinel refuses it with its own Integer, and compiles it
  # with the Integer of the interpreter
  alone = "xpin: spinel compiles bin/big.rb with --int-overflow promote, and the binary has no interpreter\n"
  out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/big.rb", dir: dir)
  checks << ["select: --dry-run on a program that spinel compiles with the Integer of the interpreter",
             st.success? && out == alone && err.empty?, out + err]
  # a C compiler that fails, first on the PATH: each run of spinel of
  # --dry-run stops at the C source
  Dir.mktmpdir do |fake|
    File.write(File.join(fake, "cc"), "#!/bin/sh\nexit 1\n")
    File.chmod(0o755, File.join(fake, "cc"))
    env = ENV_OF_RUN.merge("PATH" => "#{fake}:#{ENV.fetch('PATH')}")
    told = %w[lib/words.rb bin/big.rb].map do |file|
      Open3.capture3(env, XPIN, "compile", "--select", "--dry-run", file, chdir: dir)
    end
    checks << ["select: --dry-run does not run the C compiler",
               told.all? { |_, e, s| s.success? && e.empty? } && told[0][0].end_with?("no interpreter\n") && told[1][0] == alone,
               told.flatten.join]
  end
  checks << ["select: --dry-run makes no file in the directory of the user", Dir.children(dir).sort == entries, Dir.children(dir).sort.inspect]
  _, err, st = run(XPIN, "compile", "--select", "--rewritten", "kept", "bin/plug.rb", "-o", "plug", dir: dir)
  places = [12, 13, 17].map { |n| "xpin: bin/plug.rb:#{n}: the interpreter runs the load\n" }.join +
           "xpin: lib/deep.rb:7: the interpreter runs the load\n" \
           "xpin: built plug with the interpreter for those 4 places in "
  checks << ["select: the command tells each place that the interpreter runs",
             st.success? && err.start_with?(places) && err.lines.size == 5, err]
  checks << ["select: the files of the user are as they were", before == files.map { |f| File.read(File.join(dir, f)) }, ""]
  out, err, st = run(File.join(dir, "plug"), *args, dir: dir)
  checks << ["select: the binary gives the output of CRuby", st.success? && out == want && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1"),
                                File.join(dir, "plug"), *args, chdir: dir)
  checks << ["select: the binary gives that output with the stress of the collector",
             st.success? && out == want && err.empty?, out + err]
  # a file with a rewritten place and each file that requires it are
  # copies; the other files are links to the files of the user
  kept = File.join(dir, "kept")
  kinds = files.map { |f| File.symlink?(File.join(kept, f)) ? :link : :copy }
  # lib/deep.rb has `__FILE__` and `__dir__` before its load: the copy has
  # their values as text, and the rewrite is at the bytes of the copy
  deep = File.read(File.join(kept, "lib/deep.rb"))
  line = "    [File.basename(#{File.join(dir, "lib/deep.rb").inspect}), File.basename(#{File.join(dir, "lib").inspect}), " \
         "(::Fluxpinel.load(path); true), File.exist?(#{File.join(dir, "lib/deep.rb").inspect}), " \
         "File.basename(#{File.join(dir, "lib").inspect})]\n"
  checks << ["select: --rewritten keeps the files that spinel compiled",
             kinds == %i[copy link copy copy link] && deep.lines[6] == line, kinds.inspect + deep]
  # the copy of lib/host.rb keeps `__dir__` in its require, which spinel
  # resolves to the copy of lib/deep.rb, and has the text elsewhere
  host = File.read(File.join(kept, "lib/host.rb"))
  elsewhere = %(#{File.join(dir, "lib/host.rb").inspect} == File.join(#{File.join(dir, "lib").inspect}, "host.rb"))
  checks << ["select: a require with __dir__ in its path stays in a copy",
             host.include?(%(require File.join(__dir__, "deep")\n)) && host.include?(elsewhere), host]
  # a line with such a require and a require of a path of the run: the
  # load graph does not tell which is which, so the line gets the text
  mixed = %(require_relative "../lib/words"; p require(feature(#{File.join(dir, "bin").inspect}))\n)
  plug = File.read(File.join(kept, "bin/plug.rb"))
  checks << ["select: a line that also has a require of a path of the run gets the text", plug.lines.last == mixed, plug]
  kernel = File.expand_path("../kernel", HERE)
  out, err, st = Open3.capture3("ruby", "-r", File.join(kernel, "fluxpinel_cruby.rb"), "-I", kernel, "bin/plug.rb", *args, chdir: kept)
  checks << ["select: the files that spinel compiled give the output of CRuby under CRuby", st.success? && out == want, out + err]
  # bin/procs.rb: a Proc that a compiled method answers is a Proc for the
  # interpreter too: its methods, `&`, define_method and a default_proc
  want_procs, = Open3.capture2("ruby", "bin/procs.rb", "procs", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "bin/procs.rb", "-o", "procs", dir: dir)
  checks << ["select: a program whose compiled methods answer a Proc to the interpreter", st.success?, err]
  out, err, st = run(File.join(dir, "procs"), "procs", dir: dir)
  checks << ["select: the interpreter uses a Proc of a compiled method as CRuby does",
             st.success? && out == want_procs && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1"),
                                File.join(dir, "procs"), "procs", chdir: dir)
  checks << ["select: the interpreter uses such a Proc with the stress of the collector",
             st.success? && out == want_procs && err.empty?, out + err]
  # bin/helpers.rb: a compiled class_eval runs a block of the interpreter,
  # and a def in the block is an instance method of the class
  want_helpers, = Open3.capture2("ruby", "bin/helpers.rb", "helpers", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "bin/helpers.rb", "-o", "helpers", dir: dir)
  checks << ["select: a program whose compiled class_eval runs a block of the interpreter", st.success?, err]
  out, err, st = run(File.join(dir, "helpers"), "helpers", dir: dir)
  checks << ["select: a def in the block of a compiled class_eval is a method of the class",
             st.success? && out == want_helpers && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1"),
                                File.join(dir, "helpers"), "helpers", chdir: dir)
  checks << ["select: the block of a compiled class_eval runs with the stress of the collector",
             st.success? && out == want_helpers && err.empty?, out + err]
  _, err, st = run(XPIN, "compile", "--select", "bin/wrap.rb", "-o", "wrap", dir: dir)
  head = "xpin: bin/wrap.rb:5: a second argument or a block is not compiled\n" \
         "xpin: spinel does not compile that place, so the interpreter goes in the binary\n" \
         "xpin: the interpreter runs all of the program: bin/wrap.rb:5: a load with 2 arguments\n" \
         "xpin: built wrap with the interpreter in "
  checks << ["select: a place with no rule, and the reason", st.success? && err.start_with?(head) && err.lines.size == 4, err]
  out, err, st = run(File.join(dir, "wrap"), "plugins/sum.rb", dir: dir)
  checks << ["select: the binary of that program gives the output of CRuby", st.success? && out == want_wrap && err.empty?, out + err]
  # a line with the load that spinel refuses and a load of the program
  # that spinel compiles: the refusal has no column, so no call changes
  want_own, = Open3.capture2("ruby", "bin/own.rb", "plugins/sum.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "bin/own.rb", "-o", "own", dir: dir)
  head = "xpin: bin/own.rb:12: the compiler cannot tell the path, which may be computed when the program runs\n" \
         "xpin: spinel does not compile that place, so the interpreter goes in the binary\n" \
         "xpin: the interpreter runs all of the program: bin/own.rb:12 has 2 calls of load, " \
         "and spinel does not tell which one it refuses\n" \
         "xpin: built own with the interpreter in "
  checks << ["select: a line with two calls of load, and the reason", st.success? && err.start_with?(head) && err.lines.size == 4, err]
  out, err, st = run(File.join(dir, "own"), "plugins/sum.rb", dir: dir)
  checks << ["select: the binary of the program with two calls gives the output of CRuby",
             st.success? && out == want_own && err.empty?, out + err]
  # a program with no place for the interpreter is a binary of spinel
  # alone: the binary with the interpreter is many times its size
  want_big, = Open3.capture2("ruby", "bin/big.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "bin/big.rb", "-o", "big", dir: dir)
  checks << ["select: a program that spinel compiles with the Integer of the interpreter has no interpreter",
             st.success? && err.lines.last == alone && File.size(File.join(dir, "big")) * 4 < File.size(File.join(dir, "plug")), err]
  out, err, st = run(File.join(dir, "big"), dir: dir)
  checks << ["select: the binary of that program gives the output of CRuby", st.success? && out == want_big && err.empty?, out + err]
  # bin/mixin.rb: an include and a prepend in a method body, of the
  # modules that the caller gives
  want_mixin, = Open3.capture2("ruby", "bin/mixin.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "bin/mixin.rb", "-o", "mixin", dir: dir)
  seen = " (the compiled part does not see the module or its methods)\n"
  head = "xpin: bin/mixin.rb:8: the interpreter runs the include#{seen}" \
         "xpin: bin/mixin.rb:12: the interpreter runs the prepend#{seen}" \
         "xpin: bin/mixin.rb:27: the interpreter runs the load\nxpin: built mixin with the interpreter for those 3 places in "
  checks << ["select: a program with an include and a prepend of a module of the run", st.success? && err.start_with?(head), err]
  out, err, st = run(File.join(dir, "mixin"), dir: dir)
  checks << ["select: the interpreter runs the include and the prepend, with the output of CRuby",
             st.success? && out == want_mixin && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1"),
                                File.join(dir, "mixin"), chdir: dir)
  checks << ["select: the binary with the include gives that output with the stress of the collector",
             st.success? && out == want_mixin && err.empty?, out + err]
  out, err, st = run(File.join(dir, "mixin"), "mixin_hide.rb", dir: dir)
  checks << ["select: a prepend that hides a compiled method is an error",
             !st.success? && out.empty? && err.include?("cannot redefine Page#title: Page is compiled"), out + err]
  # An include or a prepend that the rule leaves: the compiled part
  # would not see the module, so the interpreter runs all of the program.
  kit = "module Kit\n  def kit = 1\nend\n"
  left = {
    "a constant as the module" =>
      ["class Left\n  def self.mix\n    include(Comparable)\n  end\n  mix\nend\n",
       "bin/left.rb:3: an include of a module that the call names"],
    "a method of the top level around it" =>
      ["#{kit}def mix(mod)\n  include(mod)\nend\nmix(Kit)\n",
       "bin/left.rb:5: an include in a method of the top level"],
    "no other place for the interpreter" =>
      ["#{kit}class Left\n  def self.mix(mod)\n    prepend(mod)\n  end\n  mix(Kit)\nend\n",
       "bin/left.rb:6: the prepend has no load and no autoload for the interpreter beside it, " \
       "and the compiled part does not see the module"],
    "a define_method and no load beside it" =>
      ["#{kit}class Left\n  def self.mix(mod)\n    include(mod)\n  end\n  def self.set(name, value)\n" \
       "    define_method(name) { value }\n  end\n  set(\"co\" + \"lor\", 1)\n  mix(Kit)\nend\n",
       "bin/left.rb:6: the include has no load and no autoload for the interpreter beside it, " \
       "and the compiled part does not see the module"]
  }
  left.each do |title, (text, reason)|
    at = project(root, "select", "bin/left.rb" => text)
    out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/left.rb", dir: at)
    checks << ["select: the rule leaves an include or a prepend with #{title}",
               st.success? && out.lines.last == "xpin: the interpreter runs all of the program: #{reason}\n", out + err]
  end
  # bin/erb.rb: the compiled part makes the source of each ERB with a
  # binding, and the interpreter runs the eval of that source with the
  # self and the locals of the place
  want_erb, = Open3.capture2("ruby", "bin/erb.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "--rewritten", "erbed", "bin/erb.rb", "-o", "erb", dir: dir)
  note = "the interpreter runs the template of the ERB (the template has copies of the locals, and does not see " \
         "the name of the method, the global variables and the class variables of the program, and " \
         "before the first load of a file not its private methods; " \
         "it writes an instance variable only with a value that fits the field)\n"
  places = [16, 21, 24, 29, 33, 47].map { |n| "xpin: bin/erb.rb:#{n}: #{note}" }.join +
           "xpin: built erb with the interpreter for those 6 places in "
  checks << ["select: a program with ERBs that take a binding", st.success? && err.start_with?(places), err]
  out, err, st = run(File.join(dir, "erb"), dir: dir)
  checks << ["select: the interpreter runs the templates with the self and the locals of their places",
             st.success? && out == want_erb && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1"),
                                File.join(dir, "erb"), chdir: dir)
  checks << ["select: the binary with those ERBs gives that output with the stress of the collector",
             st.success? && out == want_erb && err.empty?, out + err]
  # the compiled part makes the source, and a local that the place
  # writes after the call is nil; each line keeps its number
  erbed = File.read(File.join(dir, "erbed/bin/erb.rb"))
  # the block of the def, as a Proc that yields
  blk = "(block_given? ? proc { |*__fx_a, **__fx_k| yield(*__fx_a, **__fx_k) } : nil)"
  given = ['    out = (require "erb/compiler"; ::Fluxpinel.eval_with_block(self, "Page", ' \
           '"::Kernel.eval(__fx_src, binding, \"(erb)\", 0)", ["__fx_src", "tpl", "rows", "x", "out", "later"], ' \
           "[ERB.new(tpl, trim_mode: \"-\").src, tpl, rows, x, out, nil], __FILE__, 16, #{blk}))",
           '  def show(tpl) = (::Kernel.print((require "erb/compiler"; ::Fluxpinel.eval_with_block(self, "Page", ' \
           '"::Kernel.eval(__fx_src, binding, \"(erb)\", 0)", ["__fx_src", "tpl"], [ERB.new(tpl).src, tpl], ' \
           "__FILE__, 21, #{blk}))); nil)"]
  checks << ["select: the call of the interpreter has the source of the ERB and each local of the place",
             (given - erbed.lines(chomp: true)).empty? && erbed.lines.size == File.read(File.join(dir, "bin/erb.rb")).lines.size,
             erbed]
  # bin/erb_frame.rb: the class has methods with the names of locals,
  # and its own eval and print. A local with a name that is not ASCII
  # goes in too: the test adds it, as the file of the test is ASCII.
  frame = File.join(dir, "bin/erb_frame.rb")
  File.write(frame, File.read(frame) + "class Frame\n  def \u540d = \"METHOD\"\n\n  def named(tpl)\n    \u540d = 1\n" \
                                       "    ERB.new(tpl).result(binding)\n  end\nend\nputs f.named(\"<%= \u540d %>\")\n")
  want_frame, = Open3.capture2("ruby", "bin/erb_frame.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "bin/erb_frame.rb", "-o", "erb_frame", dir: dir)
  checks << ["select: a program whose class has methods with the names of the locals of an ERB",
             st.success? && err.lines.last.start_with?("xpin: built erb_frame with the interpreter for those 15 places in "), err]
  # The template does not have the frame of the method: with an
  # argument, the program expects the differences that the build tells.
  out, err, st = run(File.join(dir, "erb_frame"), "differences", dir: dir)
  checks << ["select: the template has each local of its place, and the differences that the build tells",
             st.success? && out == want_frame && out.include?("frame: as the build tells\n") && err.empty?, out + err]
  # A binding that the rule leaves: the interpreter runs all of the
  # program, as it does with no rule.
  head = "require \"erb\"\n"
  left = {
    "a binding in a local" => ["def r(t)\n  b = binding\n  ERB.new(t).result(b)\nend\nputs r(\"a\")\n",
                               "bin/left.rb:3: a binding that is not the one argument of `ERB.new(...).result` or `run`"],
    "an ERB in a local" => ["def r(t)\n  e = ERB.new(t)\n  e.result(binding)\nend\nputs r(\"a\")\n",
                            "bin/left.rb:4: a result whose receiver is no `ERB.new(...)` of the expression"],
    "a trim_mode that the package does not have" =>
      ["def r(t)\n  ERB.new(t, trim_mode: \"<>\").result(binding)\nend\nputs r(\"a\")\n",
       "bin/left.rb:3: a result whose receiver is an ERB.new with a trim_mode that is not the literal nil or \"-\""],
    "a trim_mode of the run" =>
      ["def r(t, m)\n  ERB.new(t, trim_mode: m).result(binding)\nend\nputs r(\"a\", \"-\")\n",
       "bin/left.rb:3: a result whose receiver is an ERB.new with a trim_mode that is not the literal nil or \"-\""],
    "keywords of the run" =>
      ["def r(t, **o)\n  ERB.new(t, **o).result(binding)\nend\nputs r(\"a\")\n",
       "bin/left.rb:3: a result whose receiver is an ERB.new with keywords that the text of the file does not show"],
    "a Method in a local" =>
      ["def name = \"n\"\ndef r(t)\n  m = method(:name)\n  ERB.new(t).result(binding)\nend\nputs r(\"a\")\n",
       "bin/left.rb:5: the local m that is a Method of the compiled part"],
    "a local that a loop writes after it" =>
      ["def r(t)\n  n = 0\n  while n < 2\n    ERB.new(t).result(binding)\n    seen = 1\n    n += 1\n  end\nend\nr(\"a\")\n",
       "bin/left.rb:5: the local seen that a loop or a block around it writes after it"],
    "a local that the code before a retry writes after it" =>
      ["def r(t)\n  n = 0\n  begin\n    n += 1\n    out = ERB.new(t).result(binding)\n    seen = 1\n    raise \"x\" if n < 2\n" \
       "  rescue RuntimeError\n    retry\n  end\n  out\nend\nputs r(\"a\")\n",
       "bin/left.rb:6: the local seen that a loop or a block around it writes after it"],
    "a place in the body of `class << self`" =>
      ["class K\n  class << self\n    def r(t) = ERB.new(t).result(binding)\n  end\nend\nputs K.r(\"a\")\n",
       "bin/left.rb:4: a template of the ERB in the body of `class << self`"],
    "the ERB in the default value of a parameter" =>
      ["def r(a = ERB.new(\"<%= [a, b].inspect %>\").result(binding), b = 1)\n  a\nend\nputs r\n",
       "bin/left.rb:2: a result of an ERB in the default value of a parameter"],
    "two lines" => ["def r(t)\n  ERB.new(t)\n     .result(binding)\nend\nputs r(\"a\")\n",
                    "bin/left.rb:4: a result of an ERB on more than one line"]
  }
  left.each do |title, (text, reason)|
    at = project(root, "select", "bin/left.rb" => head + text)
    out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/left.rb", dir: at)
    checks << ["select: the rule leaves a binding with #{title}",
               st.success? && out.lines.last == "xpin: the interpreter runs all of the program: #{reason}\n", out + err]
  end
  # bin/memo.rb: the file that the interpreter runs sets instance
  # variables that the compiled class does not name, on a compiled object
  want_memo, = Open3.capture2("ruby", "bin/memo.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "bin/memo.rb", "-o", "memo", dir: dir)
  head = "xpin: bin/memo.rb:19: the interpreter runs the load\nxpin: built memo with the interpreter for that place in "
  checks << ["select: a program whose loaded file sets instance variables of a compiled object",
             st.success? && err.start_with?(head), err]
  out, err, st = run(File.join(dir, "memo"), dir: dir)
  checks << ["select: the interpreter keeps an instance variable with no field, with the output of CRuby",
             st.success? && out == want_memo && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1"),
                                File.join(dir, "memo"), chdir: dir)
  checks << ["select: the binary with those variables gives that output with the stress of the collector",
             st.success? && out == want_memo && err.empty?, out + err]
  out, err, st = run(File.join(dir, "memo"), "memo_field", dir: dir)
  checks << ["select: a write of a variable that the compiled class names goes to the field, with the output of CRuby",
             st.success? && out == "200\n404\n/b\n" && err.empty?, out + err]
  # bin/nils.rb: nil for a variable of a compiled object, by each form of
  # a store. Where the program never has nil in it, that is a TypeError and
  # the variable stays; elsewhere the output is the one of CRuby.
  want_nils, = Open3.capture2("ruby", "bin/nils.rb", chdir: dir)
  holds = { "list" => %w[Array 3], "text" => %w[String 3], "table" => %w[Hash 1], "time" => %w[Time 1970],
            "regexp" => %w[Regexp true], "other" => %w[Other 5] }
  want_nils = want_nils.lines.map do |line|
    late = "Started other instance_variable_set: "
    next "#{late}NotImplementedError: the interpreter does not write @other of a native Started; 5\n" if line.start_with?(late)
    next "Member: TypeError: nil for list of Member, which the compiled code holds as Array and never as nil; 3\n" if line.start_with?("Member: ")
    kind, value = holds[line[/\APlain (\w+)/, 1]]
    next line unless kind
    name = line[/\APlain (\w+)/, 1]
    "#{line[/\A[^:]*/]}: TypeError: nil for @#{name} of Plain, which the compiled code holds as #{kind} and never as nil; #{value}\n"
  end.join
  _, err, st = run(XPIN, "compile", "--select", "bin/nils.rb", "-o", "nils", dir: dir)
  checks << ["select: a program whose loaded file gives nil to variables of a compiled object", st.success?, err]
  [{}, { "SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1" }].each do |env|
    out, err, st = Open3.capture3(ENV_OF_RUN.merge(env), File.join(dir, "nils"), chdir: dir)
    checks << ["select: nil is stored only where the compiled program may have it #{env}",
               st.success? && out == want_nils && err.empty?, out + err]
  end
  # bin/names.rb: the file that the interpreter runs reads constants of
  # the program and calls methods of its top level
  want_names, = Open3.capture2("ruby", "bin/names.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "--rewritten", "named", "bin/names.rb", "-o", "names", dir: dir)
  head = "xpin: bin/names.rb:24: the interpreter runs the load\nxpin: built names with the interpreter for that place in "
  checks << ["select: a program with constants and methods of the top level", st.success? && err.start_with?(head), err]
  out, err, st = run(File.join(dir, "names"), dir: dir)
  checks << ["select: the interpreter reads the constants and calls the methods of the top level",
             st.success? && out == want_names && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1"),
                                File.join(dir, "names"), chdir: dir)
  checks << ["select: the binary gives that output with the stress of the collector",
             st.success? && out == want_names && err.empty?, out + err]
  # each assignment of a constant has the call that gives the constant
  # to the interpreter, on its line; one under an `if` and one with a
  # path stay as they are. The call of a constant follows a loop on the
  # constant that has a `const_set`.
  named = File.join(dir, "named")
  given = { "bin/names.rb" => ['TOTALS = [:start, 0]; ::Fluxpinel.constant(::Object, "TOTALS", TOTALS)',
                               'RATE = 1.5; ::Fluxpinel.constant(::Object, "RATE", RATE)',
                               "UNSEEN = 1 if ARGV"],
            "lib/limits.rb" => ['  MAX = 3; ::Fluxpinel.constant(self, "MAX", MAX)',
                                '  NAMES = %w[a b]; ::Fluxpinel.constant(self, "NAMES", NAMES)',
                                '  NONE = nil; ::Fluxpinel.constant(self, "NONE", NONE)',
                                '    SIZE ||= 2; ::Fluxpinel.constant(self, "SIZE", SIZE)',
                                '  FIRST = Box.new(7); ::Fluxpinel.constant(self, "FIRST", FIRST)',
                                'Limits::LATE = "late"',
                                '  KINDS = { "Round" => 1, "Flat" => 2 }',
                                '  end; ::Fluxpinel.constant(self, "KINDS", KINDS)'] }
  texts = given.keys.map { |f| File.read(File.join(named, f)) }
  checks << ["select: each assignment of a constant gives the constant to the interpreter",
             given.values.zip(texts).all? { |lines, text| (lines - text.lines(chomp: true)).empty? } &&
             texts.map { |t| t.lines.size } == given.keys.map { |f| File.read(File.join(dir, f)).lines.size }, texts.join]
  out, err, st = Open3.capture3("ruby", "-r", File.join(kernel, "fluxpinel_cruby.rb"), "-I", kernel, "bin/names.rb", chdir: named)
  checks << ["select: the files with those calls give the output of CRuby under CRuby", st.success? && out == want_names, out + err]
  # a method of the top level that names a global variable is not one of
  # the interpreter: the list of the binary tells it. `again` and `back`
  # have more than one def, and the list has the last def of each.
  out, = Open3.capture2(ENV_OF_RUN.merge("FLUXPINEL_FILLS" => "1"), File.join(dir, "names"), chdir: dir)
  rows = [%w[i Object note 13], %w[i Object scaled 15], %w[g Object calls 22], %w[g Object again 34],
          %w[i Object back 38], %w[g Object separator 42]]
  checks << ["select: the interpreter does not define a method of the top level that names a global variable",
             out.lines.map { |l| l.chomp.split("\t").values_at(0, 2, 3, 5) } == rows, out]
  # bin/define.rb: the interpreter runs each define_method with a name of
  # the run, with the self and the locals of its place
  want_define, = Open3.capture2("ruby", "bin/define.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "--rewritten", "defined", "bin/define.rb", "-o", "define", dir: dir)
  note = "the interpreter runs the define_method (the compiled part does not see a method that it defines)\n"
  places = [17, 35, 38, 55].map { |n| "xpin: bin/define.rb:#{n}: #{note}" }.join +
           "xpin: bin/define.rb:73: the interpreter runs the load\n" \
           "xpin: lib/fields.rb:7: #{note}" \
           "xpin: built define with the interpreter for those 6 places in "
  checks << ["select: a program with define_method calls of names of the run", st.success? && err.start_with?(places), err]
  out, err, st = run(File.join(dir, "define"), dir: dir)
  checks << ["select: the interpreter defines the methods, and the file that it runs calls them",
             st.success? && out == want_define && err.empty?, out + err]
  out, err, st = Open3.capture3(ENV_OF_RUN.merge("SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1"),
                                File.join(dir, "define"), chdir: dir)
  checks << ["select: the binary gives that output with the stress of the collector",
             st.success? && out == want_define && err.empty?, out + err]
  # The call of the interpreter has the text of the define_method, the
  # classes around it (the outermost first), the locals and the place. It
  # has the lines of the define_method, so each line of the file keeps its
  # number.
  defined = File.join(dir, "defined")
  fields = File.join(dir, "lib/fields.rb")
  given = { "bin/define.rb" => ['      ::Fluxpinel.eval_with(self, "Shop Shop::Macros", "define_method(\"\#{name}\#{SEP}\#{SUFFIX}\") do |by = 1|\n' \
                                '        [name, more.size, @base + by, __LINE__, File.basename(__FILE__)]\n      end", ' \
                                '["name", "more"], [name, more], __FILE__, 17',
                                "",
                                ")",
                                '        ::Fluxpinel.eval_with(self, "Shop Shop::Item", "self.class.define_method(\"\#{kind}_it\") { @base * by }", ' \
                                '["kind", "by"], [kind, by], __FILE__, 35)',
                                '      ::Fluxpinel.eval_with(self, "Object Object::Tag", "define_method(\"\#{name}_unit\") { UNIT }", ' \
                                '["name"], [name], __FILE__, 55)'],
            "lib/fields.rb" => ['    ::Fluxpinel.eval_with(self, "Fields", "define_method(\"\#{kind}_field\") ' \
                                "{ \\\"\\\#{kind}:\\\#{at}:\\\#{File.basename(#{fields.inspect.inspect[1...-1]})}\\\" }\", " \
                                "[\"kind\", \"at\"], [kind, at], #{fields.inspect}, 7)"] }
  texts = given.keys.map { |f| File.read(File.join(defined, f)) }
  checks << ["select: the call of the interpreter has the text, the class, the locals and the place of a define_method",
             given.values.zip(texts).all? { |lines, text| (lines - text.lines(chomp: true)).empty? } &&
             texts.map { |t| t.lines.size } == given.keys.map { |f| File.read(File.join(dir, f)).lines.size }, texts.join]
  out, err, st = Open3.capture3("ruby", "-r", File.join(kernel, "fluxpinel_cruby.rb"), "-I", kernel, "bin/define.rb", chdir: defined)
  checks << ["select: the files with those calls give the output of CRuby under CRuby", st.success? && out == want_define, out + err]
  # A define_method that the rule leaves, and the reason: the text and
  # its place need one variable for the two, or the text needs what the
  # place alone has.
  left = {
    "a local that the block writes" =>
      ["    count = 0\n    define_method(\"\#{name}_up\") { count += 1 }\n",
       "a define_method that writes the local count"],
    "a local that the code after the define_method writes" =>
      ["    tag = \"x\"\n    define_method(\"\#{name}_tag\") { tag }\n    tag = \"y\"\n",
       "a define_method with the local tag that the code after it writes"],
    "a local that a loop around the define_method writes again" =>
      ["    i = 0\n    while i < 2\n      define_method(\"\#{name}_\#{i}\") { i }\n      i += 1\n    end\n",
       "a define_method with the local i that a loop or a block around it writes again"],
    "a global variable of the compiled part" =>
      ["    define_method(\"\#{name}_count\") { $count }\n",
       "a define_method with the global variable $count in it"],
    "an assignment of an instance variable" =>
      ["    define_method(\"\#{name}_set\") { |v| @value = v }\n",
       "a define_method with an assignment of @value in it"],
    "a local that is a Proc of the compiled part" =>
      ["    twice = ->(x) { x * 2 }\n    define_method(\"\#{name}_twice\") { |v| twice.call(v) }\n",
       "a define_method with the local twice that is a Proc of the compiled part"],
    "a body that is a block of the compiled part" =>
      ["    body = proc { 1 }\n    define_method(\"\#{name}_body\", &body)\n",
       "a define_method with no block of its own"],
    "a local with a Proc of another local" =>
      ["    twice = ->(x) { x * 2 }\n    body = twice\n    define_method(\"\#{name}_body\") { |v| body.call(v) }\n",
       "a define_method with the local body that is a Proc of the compiled part"],
    "a local of a block with a redo" =>
      ["    [0].each do |tag|\n      tag += 1\n      define_method(\"\#{name}_tag\") { tag } if tag == 1\n      redo if tag == 1\n    end\n",
       "a define_method with the local tag that a loop or a block around it writes again"],
    "a local of a begin with a retry" =>
      ["    tries = 1\n    begin\n      tag = tries\n      define_method(\"\#{name}_tag\") { tag } if tries == 1\n" \
       "      raise \"again\" if tries == 1\n    rescue\n      tries += 1\n      retry\n    end\n",
       "a define_method with the local tag that a loop or a block around it writes again"],
    "a numbered parameter of the block around it" =>
      ["    %w[x y].each { define_method(\"\#{name}_\#{_1}\") { 1 } }\n",
       "a define_method with the parameter _1 of the block around it"],
    "the parameter it of the block around it" =>
      ["    %w[x y].each { define_method(\"\#{name}_\#{it}\") { 1 } }\n",
       "a define_method with the parameter it of the block around it"],
    "an eval on self" =>
      ["    secret = 42\n    define_method(\"\#{name}_secret\") { self.eval(\"secret\") }\n",
       "a define_method with a call of eval in it"],
    "a binding of Kernel" =>
      ["    define_method(\"\#{name}_place\") { Kernel.binding }\n",
       "a define_method with a call of binding in it"],
    "a private with no argument before it" =>
      [nil, "a define_method after a private with no argument",
       "class Left\n  NAMES = ARGV.empty? ? %w[a] : ARGV\n  private\n  NAMES.each { |name| define_method(\"\#{name}_x\") { 1 } }\nend\n"],
    "a private before it, and a public under a condition" =>
      [nil, "a define_method after a private with no argument",
       "class Left\n  NAMES = ARGV.empty? ? %w[a] : ARGV\n  private\n  public if NAMES.empty?\n" \
       "  NAMES.each { |name| define_method(\"\#{name}_x\") { 1 } }\nend\n"]
  }
  left.each do |title, (body, reason, text)|
    text ||= "class Left\n  def self.make(name)\n#{body}  end\n  make(ARGV.empty? ? \"a\" : \"b\")\nend\n"
    line = text.lines.index { |l| l.include?("define_method") } + 1
    at = project(root, "select", "bin/left.rb" => text)
    out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/left.rb", dir: at)
    checks << ["select: the rule leaves a define_method with #{title}",
               st.success? && out.lines.last == "xpin: the interpreter runs all of the program: bin/left.rb:#{line}: #{reason}\n", out + err]
  end
  # A define_method that the rule takes: what is near it looks like a
  # reason to leave it, and is none.
  taken = {
    "a retry of a begin in the rescue around it" =>
      "    begin\n      tag = name.size\n      define_method(\"\#{name}_tag\") { tag }\n    rescue\n" \
      "      begin\n        raise \"again\" if rand > 2\n      rescue\n        retry\n      end\n    end\n",
    "a public with no argument after a private" =>
      nil
  }
  taken.each do |title, body|
    text = "class Taken\n  def self.make(name)\n#{body}  end\n  make(ARGV.empty? ? \"a\" : \"b\")\nend\n"
    text = "class Taken\n  NAMES = ARGV.empty? ? %w[a] : ARGV\n  private\n  public\n  NAMES.each { |name| define_method(\"\#{name}_x\") { 1 } }\nend\n" if body.nil?
    line = text.lines.index { |l| l.include?("define_method") } + 1
    at = project(root, "select", "bin/taken.rb" => text)
    out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/taken.rb", dir: at)
    checks << ["select: the rule takes a define_method with #{title}",
               st.success? && out.lines.first.start_with?("xpin: bin/taken.rb:#{line}: the interpreter runs the define_method "), out + err]
  end
  # bin/sends.rb: a send of a class with such a define_method asks the
  # interpreter first, which calls a method that it defined. The compiled
  # send takes any other method: one with a Symbol parameter, a private
  # one and one of the top level, which the interpreter does not call.
  want_sends, = Open3.capture2("ruby", "bin/sends.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "--rewritten", "sent", "bin/sends.rb", "-o", "sends", dir: dir)
  sent = "the interpreter runs the send (the interpreter calls a method that it defined)\n"
  places = "xpin: bin/sends.rb:14: #{note.chomp.chomp(')')}; the send of line 30 stays compiled: a send on more than one line; " \
           "the send of line 34 stays compiled: a public_send calls no private method, and the interpreter calls one)\n" \
           "xpin: bin/sends.rb:15: #{sent}" \
           "xpin: bin/sends.rb:25: #{sent}" \
           "xpin: built sends with the interpreter for those 3 places in "
  checks << ["select: the sends of a class with a define_method of the interpreter", st.success? && err.start_with?(places), err]
  out, err, st = run(File.join(dir, "sends"), dir: dir)
  checks << ["select: a send calls the method that the interpreter defined, and the compiled send calls the other methods",
             st.success? && out == want_sends && err.empty?, out + err]
  # The new text asks the interpreter, calls it, or does the send of the
  # file. The other sends are as in the file.
  text = File.read(File.join(dir, "sent/bin/sends.rb"))
  given = ["      return (::Fluxpinel.defines?(self, name.to_s) ? ::Fluxpinel.call(self, name.to_s, [*args]) : send(name, *args))",
           "  def relay(name, a) = (::Fluxpinel.defines?(self, name.to_s) ? ::Fluxpinel.call(self, name.to_s, [a]) : send(name, a))",
           "    send(name,", "  def open(name) = public_send(name, 3)", "  def fixed(x) = send(:twice, x)"]
  checks << ["select: the new text of a send asks the interpreter, and has the send of the file",
             (given - text.lines(chomp: true)).empty? && text.lines.size == File.read(File.join(dir, "bin/sends.rb")).lines.size, text]
  out, err, st = Open3.capture3("ruby", "-r", File.join(kernel, "fluxpinel_cruby.rb"), "-I", kernel, "bin/sends.rb", chdir: File.join(dir, "sent"))
  checks << ["select: the file with those sends gives the output of CRuby under CRuby", st.success? && out == want_sends, out + err]
  # A send that stays compiled, and the reason in the note of the
  # define_method.
  stays = {
    "a block" => ["send(name, *args) { 1 }", "a send with a block"],
    "keywords" => ["send(name, *args, k: 1)", "a send with keywords"],
    "a name that is a call" => ["send(name.to_s, *args)", "a send with a name that is no local variable"],
    "its name in a splat" => ["__send__(*args)", "a __send__ with a name that is no local variable"],
    "a public_send" => ["public_send(name, *args)", "a public_send calls no private method, and the interpreter calls one"],
    "a send around it" => ["send(name, send(name, 1))", "a send in the arguments of a send"],
    "a heredoc" => ["send(name, <<~T.strip)\n      text\n    T", "a send with a heredoc"]
  }
  stays.each do |title, (send, reason)|
    text = "class Stay\n  def method_missing(name, *args)\n    self.class.define_method(name) { 1 }\n    #{send}\n  end\nend\n" \
           "Stay.new.x if ARGV.size > 9\n"
    at = project(root, "select", "bin/stay.rb" => text)
    out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/stay.rb", dir: at)
    want = "xpin: bin/stay.rb:3: the interpreter runs the define_method (the compiled part does not see a method that it " \
           "defines; the send of line 4 stays compiled: #{reason})\n"
    checks << ["select: a send stays compiled with #{title}", st.success? && out.lines.first == want, out + err]
  end
  # bin/settings.rb: the interpreter runs the call on a singleton class,
  # with the self and the locals of its place, and the file that it runs
  # calls the methods of that call.
  want_settings, = Open3.capture2("ruby", "bin/settings.rb", chdir: dir)
  _, err, st = run(XPIN, "compile", "--select", "--rewritten", "set", "bin/settings.rb", "-o", "settings", dir: dir)
  places = "xpin: bin/settings.rb:10: the interpreter runs the singleton_class (the compiled part does not see a method that it defines)\n" \
           "xpin: bin/settings.rb:27: the interpreter runs the load\n" \
           "xpin: built settings with the interpreter for those 2 places in "
  checks << ["select: a program with a call on a singleton class", st.success? && err.start_with?(places), err]
  out, err, st = run(File.join(dir, "settings"), dir: dir)
  checks << ["select: the interpreter defines the methods of a singleton class, and the file that it runs calls them",
             st.success? && out == want_settings && err.empty?, out + err]
  # The call of the interpreter has the whole call on the singleton
  # class, and the lines of that call.
  text = File.read(File.join(dir, "set/bin/settings.rb"))
  given = '    ::Fluxpinel.eval_with(self, "Config", "singleton_class.class_eval do\n      define_method(option) { value }\n' \
          '      define_method(\"\#{option}?\") { !!value }\n    end", ["option", "value"], [option, value], __FILE__, 10'
  checks << ["select: the call of the interpreter has the whole call on a singleton class",
             text.lines(chomp: true).include?(given) && text.lines.size == File.read(File.join(dir, "bin/settings.rb")).lines.size, text]
  # A call on a singleton class that the rule leaves, and one that is no
  # place of the rule.
  left = {
    "a global variable in its block" =>
      ["    singleton_class.define_method(option) { $count }\n",
       "bin/left.rb:3: a singleton_class with the global variable $count in it"],
    "a Proc of the compiled part" =>
      ["    body = proc { value }\n    singleton_class.define_method(option, &body)\n",
       "bin/left.rb:4: a singleton_class with the local body that is a Proc of the compiled part"],
    "no call on it" =>
      ["    s = singleton_class\n    s.define_method(option) { value }\n",
       "bin/left.rb:3: a singleton_class that is a value"]
  }
  left.each do |title, (body, reason)|
    text = "class Left\n  def self.set(option, value)\n#{body}  end\n  set(ARGV.empty? ? \"a\" : \"b\", 1)\nend\n"
    at = project(root, "select", "bin/left.rb" => text)
    out, err, st = run(XPIN, "compile", "--select", "--dry-run", "bin/left.rb", dir: at)
    checks << ["select: the rule leaves a call on a singleton class with #{title}",
               st.success? && out.lines.last == "xpin: the interpreter runs all of the program: #{reason}\n", out + err]
  end
end

# The sections in threads, and their checks in the order of the list.
# XPIN_TEST_SERIAL in the environment runs them one after another, to read
# the load of one section alone.
# A script that the program loads defines a compiled method again: an error.
# The compiled file itself, loaded again, is none, until its content
# changes.
def section_redefine(checks, root, _prefix, _sources)
  dir = project(root, "redefine")
  _, err, st = run(XPIN, "compile", "--select", "bin/acc.rb", "-o", "acc", dir: dir)
  checks << ["redefine: compile --select makes the binary", st.success?, err]
  acc = File.join(dir, "acc")
  ["lib/acc.rb", "plugins/fresh.rb", "plugins/sort.rb", "plugins/helpers_fresh.rb", "plugins/set_fresh.rb"].each do |file|
    want, = Open3.capture2("ruby", "bin/acc.rb", file, chdir: dir)
    out, err, st = run(acc, file, dir: dir)
    checks << ["redefine: #{file} runs as under CRuby", st.success? && out == want && err.empty?, out + err]
  end
  ["plugins/twice.rb", "plugins/hidden.rb"].each do |file|
    out, err, st = run(acc, file, dir: dir)
    name = File.basename(file, ".rb")
    checks << ["redefine: #{file} is an error", !st.success? && out == "4\n" &&
               err.include?("cannot redefine Acc##{name}: Acc is compiled, and compiled code keeps the old method"), out + err]
  end
  { "top" => "Object#label: it", "top_object" => "Object#label: it", "top_class" => "Acc#label: Acc" }.each do |file, what|
    out, err, st = run(acc, "plugins/#{file}.rb", dir: dir)
    checks << ["redefine: #{file} is an error", !st.success? && out == "4\n" &&
               err.include?("cannot redefine #{what} is compiled, and compiled code keeps the old method"), out + err]
  end
  # an include, a prepend or a define_method of the program, of a module
  # or a name that the script gives
  { "helpers" => "Low#twice: Low", "helpers_nested" => "Low#n: Low", "helpers_compiled" => "Low#twice: Low",
    "front" => "Acc#twice: Acc", "set" => "Acc.kind: Acc", "field" => "Low#n: Low" }.each do |file, what|
    out, err, st = run(acc, "plugins/#{file}.rb", dir: dir)
    checks << ["redefine: #{file} is an error", !st.success? && out == "4\n" &&
               err.include?("cannot redefine #{what} is compiled, and compiled code keeps the old method"), out + err]
  end
  File.write(File.join(dir, "lib/acc.rb"), File.read(File.join(dir, "lib/acc.rb")).sub("* 2", "* 3"))
  out, err, st = run(acc, "lib/acc.rb", dir: dir)
  checks << ["redefine: the compiled file with another content is an error",
             !st.success? && out == "4\n" && err.include?("cannot redefine Acc#"), out + err]
end

SECTIONS = %i[section_aot section_main section_packages section_background section_failed section_failures
              section_executables section_commands section_compile section_compile_reads section_compile_places
              section_compile_irb section_compile_gems section_select section_redefine].freeze
checks = []
Dir.mktmpdir do |root|
  root = File.realpath(root)
  one = ->(name) { [].tap { |list| send(name, list, root, prefix, sources) } }
  lists = ENV["XPIN_TEST_SERIAL"] ? SECTIONS.map(&one) : SECTIONS.map { |name| Thread.new { one.call(name) } }.map(&:value)
  checks = lists.flatten(1)
end

failed = checks.reject { |_, ok, _| ok }
checks.each do |what, ok, detail|
  puts "#{ok ? 'ok' : 'NG'} #{what}"
  puts detail.lines.first(12).map { |l| "   #{l}" } unless ok
end
puts "#{checks.size - failed.size}/#{checks.size} passed"
exit(failed.empty? ? 0 : 1)
