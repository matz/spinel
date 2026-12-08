# spinel_run.rb -- `spinel run` and `spinel irb`: the compiler of spinel
# starts the interpreter that is beside it (src/main.c of spinel,
# exec_interpreter).
#
# Usage: ruby test/spinel_run.rb SPINEL_BIN FLUXPINEL
#
# SPINEL_BIN is the compiler, bin/spinel of spinel. FLUXPINEL is the binary
# of the interpreter. The test makes a directory with a copy of the
# compiler and a link to the interpreter by the name fluxpinel, which is
# what `make fluxpinel` of spinel puts in bin/. Each case runs in test/cli,
# as the cases of test/cli.rb do.
#
# A case passes when stdout matches :out, the status is :status (0 by
# default), and stderr matches :stderr when the case has one. A case with
# bare: true runs the copy of the compiler in a directory with no
# interpreter.

require "open3"
require "tmpdir"
require "fileutils"

spinel, fluxpinel = ARGV
abort "usage: ruby test/spinel_run.rb SPINEL_BIN FLUXPINEL" unless spinel && fluxpinel
spinel = File.expand_path(spinel)
fluxpinel = File.expand_path(fluxpinel)
DIR = File.expand_path("cli", __dir__)

CASES = [
  # run: the command line of ruby
  { args: ["run", "-e", "p [$0, ARGV]", "a", "b"], out: /\A\["-e", \["a", "b"\]\]\n\z/ },
  { args: ["run", "args.rb", "x", "-e"], out: /"x", "-e"/ },
  { args: ["run", "-e", "exit 3"], out: /\A\z/, status: 3 },
  { args: ["run"], stdin: "p [$0, 1 + 1]\n", out: /\A\["-", 2\]\n\z/ },
  # a file with the name of a subcommand of the interpreter is the program
  { args: ["run", "build", "a"], out: /\A\[:the_file_build, \["a"\]\]\n\z/ },
  { args: ["run", "-e", "p ARGV", "doctor"], out: /\A\["doctor"\]\n\z/ },
  # irb: IRB on stdin, and the arguments are its options; HOME keeps the
  # history out of the home of the user
  { args: ["irb", "-f", "--nocolorize", "--noprompt"], stdin: "1 + 1\n[$0, ARGV]\n",
    env: { "HOME" => Dir.tmpdir }, out: /^2\n.*^\["irb", \[\]\]\n/m },
  # no interpreter beside the compiler: one line names the make target
  { bare: true, args: ["run", "args.rb"], out: /\A\z/, status: 4, stderr: /\Aspinel: cannot run .*\/fluxpinel \(build it with `make fluxpinel`\)\n\z/ },
  { bare: true, args: ["irb"], out: /\A\z/, status: 4, stderr: /\Aspinel: cannot run .*\/fluxpinel \(build it with `make fluxpinel`\)\n\z/ },
].freeze

failed = 0
Dir.mktmpdir("spinel-run") do |tmp|
  with = File.join(tmp, "with")
  bare = File.join(tmp, "bare")
  [with, bare].each do |d|
    FileUtils.mkdir_p(d)
    FileUtils.cp(spinel, File.join(d, "spinel"))
  end
  File.symlink(fluxpinel, File.join(with, "fluxpinel"))

  CASES.each do |c|
    cmd = File.join(c[:bare] ? bare : with, "spinel")
    out, err, st = Open3.capture3(c[:env] || {}, cmd, *c[:args], stdin_data: c[:stdin] || "", chdir: DIR)
    want = c.fetch(:status, 0)
    why = "stdout #{out.inspect} does not match #{c[:out].inspect}" unless c[:out].match?(out)
    why ||= "status #{st.exitstatus}, not #{want}" unless st.exitstatus == want
    why ||= "stderr #{err.inspect} does not match #{c[:stderr].inspect}" if c[:stderr] && !c[:stderr].match?(err)
    puts "#{why ? 'NG' : 'ok'} spinel #{c[:args].join(' ')}#{c[:stdin] ? ' < stdin' : ''}#{c[:bare] ? ' (no interpreter)' : ''}"
    next unless why
    failed += 1
    puts "   #{why}"
    puts "   #{st.inspect.sub(/pid \d+ /, '')}"
    puts "   stderr #{err.inspect}" unless err.empty?
  end
end
puts "#{CASES.size - failed}/#{CASES.size} passed"
exit(failed == 0 ? 0 : 1)
