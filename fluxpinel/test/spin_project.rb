# spin_project.rb -- spin on a project with the section [fluxpinel]: spin
# of spinel hands the commands of the project to the interpreter that is
# beside the compiler (tools/spin.rb of spinel, hand_to_interpreter).
#
# Usage: ruby test/spin_project.rb SPIN SPINEL_BIN FLUXPINEL
#
# SPIN and SPINEL_BIN are bin/spin and bin/spinel of spinel. FLUXPINEL is
# the binary of the interpreter. The test makes a directory with a copy of
# spin and of the compiler and a link to the interpreter by the name
# fluxpinel, which is what `make fluxpinel` of spinel puts in bin/. The
# project has the section with no setting, so the interpreter runs the
# program and no build starts.
#
# A case passes when stdout matches :out, the status is :status (0 by
# default), and stderr matches :stderr (nothing by default). A case with
# bare: true runs the copy of spin in a directory with no interpreter.

require "open3"
require "tmpdir"
require "fileutils"

spin, spinel, fluxpinel = ARGV
abort "usage: ruby test/spin_project.rb SPIN SPINEL_BIN FLUXPINEL" unless spin && spinel && fluxpinel
spin = File.expand_path(spin)
spinel = File.expand_path(spinel)
fluxpinel = File.expand_path(fluxpinel)

# the options of IRB for a session on stdin: no file of the user, and the
# plain prompt
IRB_OPTIONS = %w[-- -f --nocolorize --nomultiline --nosingleline --simple-prompt].freeze
NO_INTERPRETER = /\Aspin: `spin \w+` of this project runs the interpreter, which is not beside spinel \(build it with `make fluxpinel`\)\n\z/

CASES = [
  # run: the interpreter runs bin/app.rb, which evaluates its argument
  { args: ["run", "--", "1 + 2"], out: /\A3\n\z/ },
  { args: ["run", "app", "--", "ARGV"], out: /\A\["ARGV"\]\n\z/ },
  { args: ["run", "--", "exit 5"], out: /\A\z/, status: 5 },
  # the messages of the interpreter name spin
  { args: ["check"], out: /\Astep 0: .*^      spin check FILE tells whether spinel compiles FILE\n\z/m },
  { args: ["status"], out: /\Athe project has no build\n\z/ },
  { args: ["build"], out: /\A/, status: 1, stderr: /^spin: .*\[fluxpinel\] has no aot and no package has C code/ },
  { args: ["run", "other"], out: /\A\z/, status: 1, stderr: /\Aspin: bin\/other\.rb is not a file\n\z/ },
  # console: IRB on stdin
  { args: ["console", *IRB_OPTIONS], stdin: "1 + 1\n", out: /^=> 2\n/, stderr: // },
  # no interpreter beside the compiler: one line names the make target
  { bare: true, args: ["run"], out: /\A\z/, status: 1, stderr: NO_INTERPRETER },
  { bare: true, args: ["check"], out: /\A\z/, status: 1, stderr: NO_INTERPRETER },
].freeze

failed = 0
Dir.mktmpdir("spin-project") do |tmp|
  tmp = File.realpath(tmp)
  with = File.join(tmp, "with")
  bare = File.join(tmp, "bare")
  [with, bare].each do |d|
    FileUtils.mkdir_p(d)
    FileUtils.cp(spin, File.join(d, "spin"))
    FileUtils.cp(spinel, File.join(d, "spinel"))
  end
  File.symlink(fluxpinel, File.join(with, "fluxpinel"))
  project = File.join(tmp, "project")
  FileUtils.mkdir_p(File.join(project, "bin"))
  File.write(File.join(project, "spin.toml"), "[package]\nname = \"app\"\nversion = \"0.1.0\"\n\n[fluxpinel]\n")
  File.write(File.join(project, "bin/app.rb"), "p eval(ARGV[0])\n")
  # HOME keeps the history of IRB out of the home of the user
  env = { "HOME" => tmp, "RUBYLIB" => nil, "RUBYOPT" => nil }

  CASES.each do |c|
    cmd = File.join(c[:bare] ? bare : with, "spin")
    out, err, st = Open3.capture3(env, cmd, *c[:args], stdin_data: c[:stdin] || "", chdir: project)
    want = c.fetch(:status, 0)
    stderr = c.fetch(:stderr, /\A\z/)
    why = "stdout #{out.inspect} does not match #{c[:out].inspect}" unless c[:out].match?(out)
    why ||= "status #{st.exitstatus}, not #{want}" unless st.exitstatus == want
    why ||= "stderr #{err.inspect} does not match #{stderr.inspect}" unless stderr.match?(err)
    puts "#{why ? 'NG' : 'ok'} spin #{c[:args].join(' ')}#{c[:stdin] ? ' < stdin' : ''}#{c[:bare] ? ' (no interpreter)' : ''}"
    next unless why
    failed += 1
    puts "   #{why}"
    puts "   #{st.inspect.sub(/pid \d+ /, '')}"
    puts "   stderr #{err.inspect}" unless err.empty?
  end

  # spin compiled nothing: the interpreter ran the program
  made = Dir.exist?(File.join(project, "build/bin"))
  puts "#{made ? 'NG' : 'ok'} spin made no build/bin"
  failed += 1 if made
end
puts "#{CASES.size + 1 - failed}/#{CASES.size + 1} passed"
exit(failed == 0 ? 0 : 1)
