# install.rb -- check an install of Fluxpinel (make install PREFIX=dir).
#
# Usage: ruby test/install.rb PREFIX CHECKOUT SPINEL
#
# Each check runs a command of PREFIX/bin in a directory of its own, with
# no RUBYLIB. CHECKOUT and SPINEL are the directories that the install
# came from: no file that a command loads is under one of them, except
# under PREFIX (make test-install puts PREFIX in the checkout).

require "open3"
require "tmpdir"

prefix, *sources = ARGV.map { |d| File.expand_path(d) }
abort "usage: ruby test/install.rb PREFIX CHECKOUT SPINEL" unless sources.size == 2
BIN = File.join(prefix, "bin")
ENV_OF_RUN = { "RUBYLIB" => nil, "RUBYOPT" => nil, "NO_COLOR" => "1" }.freeze

def run(name, *args, stdin: "", dir:)
  Open3.capture3(ENV_OF_RUN.merge("HOME" => dir), File.join(BIN, name), *args, stdin_data: stdin, chdir: dir)
end

# The files and the directories that a program sees after it loads the
# libraries of each kind: of Fluxpinel, of spinel and of --irb.
PATHS = <<~RUBY
  require "json"
  require "set"
  require "forwardable"
  require "reline"
  require "irb"
  puts $LOAD_PATH, $LOADED_FEATURES
RUBY

checks = []
Dir.mktmpdir do |dir|
  %w[fluxpinel xpin ruby irb].each do |name|
    checks << ["bin/#{name} is there", File.executable?(File.join(BIN, name)), ""]
  end

  out, err, st = run("ruby", "-e", "p 1 + 1", dir: dir)
  checks << ["ruby -e runs", st.success? && out == "2\n", out + err]

  out, err, st = run("ruby", "-e", PATHS, dir: dir)
  paths = out.lines(chomp: true).select { |l| l.start_with?("/") }
  outside = paths.reject { |l| l.start_with?(prefix + "/") }
                 .select { |l| sources.any? { |s| l.start_with?(s + "/") } }
  checks << ["the libraries load", st.success? && paths.size > 10, out + err]
  checks << ["no loaded file is in the checkout or in spinel", outside.empty?, outside.first(5).join("\n")]

  out, err, st = run("irb", "-f", "--nocolorize", "--noprompt", stdin: "6 * 7\n", dir: dir)
  checks << ["irb gives a value", st.success? && out.include?("42\n"), out + err]

  out, err, st = run("xpin", "doctor", dir: dir)
  checks << ["xpin doctor runs", [0, 1].include?(st.exitstatus) && out.include?("cc\n"), out + err]

  out, err, st = run("ruby", "doctor", dir: dir)
  checks << ["ruby has no subcommand", !st.success? && out.empty?, out + err]
end

failed = checks.reject { |_, ok, _| ok }
checks.each do |what, ok, detail|
  puts "#{ok ? 'ok' : 'NG'} #{what}"
  puts detail.lines.first(8).map { |l| "   #{l}" } unless ok
end
puts "#{checks.size - failed.size}/#{checks.size} passed"
exit(failed.empty? ? 0 : 1)
