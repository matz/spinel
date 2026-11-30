# xpin.rb -- check `xpin build` on the projects of test/xpin.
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

def run(*cmd, dir:)
  Open3.capture3(ENV_OF_RUN, *cmd, chdir: dir)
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

checks = []
Dir.mktmpdir do |root|
  root = File.realpath(root)

  # step 2: a class of native code, and a program that is the same in
  # CRuby, in the interpreter and in the binary
  dir = project(root, "aot")
  want, = Open3.capture2("ruby", "bin/app.rb", "x", "y", chdir: dir)
  out, err, st = run(RUBY, "bin/app.rb", "x", "y", dir: dir)
  checks << ["aot: the interpreter gives the output of CRuby", st.success? && out == want, out + err]
  out, err, st = run(XPIN, "build", dir: dir)
  checks << ["aot: xpin build", st.success? && out.empty? && err.include?("built build/xpin/fluxpinel in "), out + err]
  built = File.join(dir, "build/xpin/fluxpinel")
  out, err, st = run(built, "bin/app.rb", "x", "y", dir: dir)
  checks << ["aot: the binary gives the output of CRuby", st.success? && out == want, out + err]
  probe = 'p require_relative("lib/tally"), Tally.instance_method(:total).source_location'
  out, err, st = run(built, "-e", probe, dir: dir)
  checks << ["aot: Tally is native code in the binary", st.success? && out == "false\nnil\n", out + err]
  out, err, st = run(RUBY, "-e", probe, dir: dir)
  checks << ["aot: Tally is Ruby in the interpreter", st.success? && out.start_with?("true\n[\""), out + err]
  record = File.read(File.join(dir, "build/xpin/built"))
  checks << ["aot: the record names the source files",
             %w[spin.toml lib/aot.rb lib/tally.rb].all? { |f| record.include?("source=#{dir}/#{f}\n") }, record]
  log = File.read(File.join(dir, "build/xpin/build.log"))
  found = outside(log, prefix, sources)
  checks << ["aot: the build reads no file of the sources of the install", found.empty?, found.first(5).join("\n")]

  # step 4: a native program
  dir = project(root, "main")
  out, err, st = run(XPIN, "build", dir: dir)
  checks << ["main: xpin build", st.success? && out.empty?, out + err]
  out, err, st = run(File.join(dir, "build/xpin/fluxpinel"), "1 + 2", "App.twice(21)", "2**64", dir: dir)
  want = "native main: 3\n1 + 2 => 3\nApp.twice(21) => 42\n2**64 => 18446744073709551616\n"
  checks << ["main: the binary starts at App.main", st.success? && out == want, out + err]

  # step 1: a package with C code and no native part of the project. The
  # projects name the package as ../pkg/gauge.
  FileUtils.cp_r(File.join(HERE, "xpin", "pkg"), File.join(root, "pkg"))
  dir = project(root, "deps")
  out, err, st = run(XPIN, "build", "--allow-native-build", dir: dir)
  checks << ["deps: xpin build", st.success? && out.empty? && !err.include?("spinel compiles"), out + err]
  built = File.join(dir, "build/xpin/fluxpinel")
  out, err, st = run(built, "bin/app.rb", dir: dir)
  checks << ["deps: the binary calls the C code of the package", st.success? && out == "16\ndeps=16\nfalse\n", out + err]
  out, err, st = run(RUBY, "-I", File.join(root, "pkg/gauge"), "bin/app.rb", dir: dir)
  checks << ["deps: the interpreter alone has no such C code",
             !st.success? && err.include?("FFI function sp_gauge_scale not found"), out + err]
  record = File.read(File.join(dir, "build/xpin/built"))
  checks << ["deps: the record has the flags of spin", record.match?(%r{^flags=--strict-require -I #{root}/pkg/gauge .*--link }), record]
  log = File.read(File.join(dir, "build/xpin/build.log"))
  found = outside(log, prefix, sources)
  checks << ["deps: the build reads no file of the sources of the install", found.empty?, found.first(5).join("\n")]

  # a native part that uses the package: the class of the package is
  # native code too, and the require of it in the program runs nothing
  dir = project(root, "depaot")
  out, err, st = run(XPIN, "build", dir: dir)
  checks << ["depaot: xpin build", st.success? && out.empty?, out + err]
  out, err, st = run(File.join(dir, "build/xpin/fluxpinel"), "bin/app.rb", dir: dir)
  checks << ["depaot: the native part and the program use the package",
             st.success? && out == "meter=15\napp=11\ntrue\ntrue\n", out + err]

  # the failures: status 1, one message, no binary
  toml = "[package]\nname = \"t\"\n\n[fluxpinel]\n"
  [
    ["no spin.toml", { "spin.toml" => nil }, /\Axpin: no spin\.toml in /],
    ["no aot", { "spin.toml" => toml }, /spin\.toml: \[fluxpinel\] has no aot/],
    ["a setting that is not one", { "spin.toml" => toml + "aot = \"lib/aot.rb\"\nkernel = \"x\"\n" },
     /spin\.toml:6: \[fluxpinel\] has no setting kernel \(the settings: aot, main, on_stale\)/],
    ["a value that is not a string", { "spin.toml" => toml + "aot = [\"lib/aot.rb\"]\n" },
     /spin\.toml:5: the value of aot is not a string/],
    ["an aot that is not a file", { "spin.toml" => toml + "aot = \"lib/nope.rb\"\n" }, /aot names lib\/nope\.rb, which is not a file/],
    ["a main that is not a method", { "spin.toml" => toml + "aot = \"lib/aot.rb\"\nmain = \"main\"\n" },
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
  checks << ["failure: an argument", st.exitstatus == 1 && err == "xpin: build takes --allow-native-build and no other argument\n", out + err]
end

failed = checks.reject { |_, ok, _| ok }
checks.each do |what, ok, detail|
  puts "#{ok ? 'ok' : 'NG'} #{what}"
  puts detail.lines.first(12).map { |l| "   #{l}" } unless ok
end
puts "#{checks.size - failed.size}/#{checks.size} passed"
exit(failed.empty? ? 0 : 1)
