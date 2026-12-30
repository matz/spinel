# run.rb -- run each test program under CRuby and Fluxpinel and compare.
#
# Usage: ruby test/run.rb [--require FILE.rb]... [--refused LIST] FLUXPINEL DIR...
#
# A test passes when stdout and the exit status are the same. stderr is not
# compared: the two report an uncaught exception in different words. A
# test with a FILE.expected compares with it instead of CRuby (status 0).
# With --require, CRuby requires each file first: the kernel of the host
# build, as the host build of Fluxpinel has it. The tests in the file LIST
# (one name on a line) redefine a builtin method: each of them has to end
# with the error of the host build for that (docs/design.md, section 5.1).
# A name with no test is no failure: the test can be in an open pull request.

require "open3"
require "tmpdir"
require "fileutils"

args = ARGV.dup
# CRuby runs with frozen string literals, the default of Fluxpinel and of
# spinel, and with the default gems of its release (test/default_gems.rb).
ruby = ["ruby", "--enable-frozen-string-literal",
        *%w[error_highlight did_you_mean syntax_suggest].map { |f| "--disable-#{f}" },
        "-r", File.join(__dir__, "default_gems.rb")]
ruby += ["-r", File.expand_path(args.shift(2).last)] while args.first == "--require"
refused = args.first == "--refused" ? File.readlines(args.shift(2).last, chomp: true).grep_v(/\A(#|\z)/) : []
fluxpinel, *dirs = args
# The objects that ffi_source compiles (test/m3/ffi_source.rb) go in a
# cache of the run, not in the cache of the user.
unless ENV["FLUXPINEL_CACHE"]
  ENV["FLUXPINEL_CACHE"] = Dir.mktmpdir("fx-ffi-source")
  at_exit { FileUtils.rm_rf(ENV["FLUXPINEL_CACHE"]) }
end
abort "usage: ruby test/run.rb [--require FILE.rb]... [--refused LIST] FLUXPINEL DIR..." if fluxpinel.nil? || dirs.empty?

# The answer of a run is [stdout, exit status]. *detail gets what a failed
# test reports beside it: the signal that ended the run, its seconds and
# the last lines of its stderr.
def run(*cmd, detail: nil)
  started = Process.clock_gettime(Process::CLOCK_MONOTONIC)
  out, err, st = Open3.capture3(*cmd)
  if detail
    detail[:signal] = st.termsig
    detail[:seconds] = Process.clock_gettime(Process::CLOCK_MONOTONIC) - started
    detail[:stderr] = err
  end
  [out, st.exitstatus]
end

# The name of the signal n, as "SIGKILL (9)".
def signal_name(n) = "SIG#{Signal.signame(n) || '?'} (#{n})"

files = dirs.flat_map { |d| Dir.glob(File.join(d, "*.rb")).sort }
REDEFINES = /cannot redefine \S+: it is a builtin method/
failed = files.reject do |f|
  if refused.include?(File.basename(f, ".rb"))
    detail = {}
    _, status = run(fluxpinel, f, detail: detail)
    ok = status == 1 && detail[:stderr].match?(REDEFINES)
    puts "#{ok ? 'ok' : 'NG'} #{f} (refused)"
    puts "   fluxpinel: status #{status}, and no error for a builtin method: take its name out of the list of --refused" unless ok
    next ok
  end
  # A program in the dialect of spinel (ffi_func) has no CRuby answer: its
  # answer is FILE.expected, the output of the program that spinel compiles.
  want = File.exist?("#{f}.expected") ? [File.read("#{f}.expected"), 0] : run(*ruby, f)
  detail = {}
  got = run(fluxpinel, f, detail: detail)
  ok = want == got
  puts "#{ok ? 'ok' : 'NG'} #{f}"
  unless ok
    puts "   ruby: status #{want[1]}, #{want[0].lines.size} lines"
    puts "   fluxpinel: status #{got[1]}, #{got[0].lines.size} lines"
    puts "   fluxpinel: ended by #{signal_name(detail[:signal])}" if detail[:signal]
    puts format("   fluxpinel: ran %.1f s", detail[:seconds])
    puts "   the test redefines a builtin method: add its name to test/host_refused.txt" if detail[:stderr].match?(REDEFINES)
    tail = detail[:stderr].lines.last(20)
    unless tail.empty?
      puts "   fluxpinel: stderr (last #{tail.size} lines):"
      tail.each { |l| puts "     #{l.scrub.chomp[0, 300]}" }
    end
    want[0].lines.zip(got[0].lines).each_with_index do |(w, g), i|
      next if w == g
      puts "   first diff at line #{i + 1}:"
      puts "     ruby: #{w.inspect}"
      puts "     fluxpinel: #{g.inspect}"
      break
    end
  end
  ok
end
puts "#{files.size - failed.size}/#{files.size} passed"
exit(failed.empty? ? 0 : 1)
