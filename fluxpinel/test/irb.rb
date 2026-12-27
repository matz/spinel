# irb.rb -- run each session of a directory under the IRB of CRuby and
# under `fluxpinel --irb`, and compare what the two print.
#
# Usage: ruby test/irb.rb FLUXPINEL DIR LIBS
#
# LIBS is the directory of the libraries of --irb (deps/libs). CRuby runs
# LIBS/irb/exe/irb with the lib directories of irb, reline, rdoc and
# did_you_mean of LIBS before its own, so the two sides run the same
# files. prism on its side is the gem of the version that Fluxpinel runs
# (test/irb_prism.rb). The other default gems are those of its release
# (test/default_gems.rb).
#
# A session is a file DIR/NAME.txt: the lines that IRB reads from stdin,
# with no terminal. A session passes when the two outputs (stdout, then
# stderr) are the same after these changes:
#
# - An address (0x000071e2...) reads 0xADDR.
# - A time that `measure` prints reads 0.0s.
# - A line of a backtrace after the first ("\tfrom ...") goes. The launcher
#   of each side has frames of its own, and Fluxpinel has no line for the
#   methods that CRuby calls inside a builtin method.
#
# The first difference of a failed session shows with its line number.

require "tmpdir"
require_relative "../tools/run_limited"

fluxpinel, dir, libs = ARGV
abort "usage: ruby test/irb.rb FLUXPINEL DIR LIBS" unless libs
fluxpinel = File.expand_path(fluxpinel)
libs = File.expand_path(libs)
abort "irb.rb: no #{libs}/irb: run `make libs`" unless File.directory?(File.join(libs, "irb"))
CRUBY_IRB = ["ruby", *%w[error_highlight did_you_mean syntax_suggest].map { |f| "--disable-#{f}" },
             *%w[irb reline rdoc did_you_mean].flat_map { |n| ["-I", File.join(libs, n, "lib")] },
             "-r", File.join(__dir__, "irb_prism.rb"), "-r", File.join(__dir__, "default_gems.rb"),
             File.join(libs, "irb/exe/irb")].freeze

# The version of the prism of LIBS, which make libs wrote in its stamp.
# CRuby runs the gem of that version (test/irb_prism.rb), which make gems
# installs (Gemfile).
PRISM_VERSION = File.read(File.join(libs, "prism/.stamp"))[/\Aprism (\S+)/, 1] or
  abort "irb.rb: no version of prism in #{libs}/prism/.stamp: run `make libs`"
unless system({ "FX_PRISM_VERSION" => PRISM_VERSION }, "ruby", "-r", File.join(__dir__, "irb_prism.rb"), "-e", "",
              err: File::NULL)
  abort "irb.rb: CRuby has no gem of prism #{PRISM_VERSION}, the version that Fluxpinel runs. " \
        "Give the Gemfile that version and run `make gems`"
end

OPTIONS = %w[-f --nocolorize --nomultiline --nosingleline --simple-prompt].freeze
LIMIT = 120

def normal(text)
  text.lines.reject { |l| l.start_with?("\tfrom ") }.join
      .gsub(/0x\h+(\.\.\.)?/, "0xADDR")
      .gsub(/processing time: [\d.]+s/, "processing time: 0.0s")
end

def session(cmd, input, home)
  env = { "HOME" => home, "NO_COLOR" => "1", "IRBRC" => nil, "XDG_CONFIG_HOME" => home,
          "FX_PRISM_VERSION" => PRISM_VERSION }
  out, err, status = RunLimited.capture3(env, cmd + OPTIONS, limit: LIMIT, stdin_data: input)
  [normal(out + err), status]
end

files = Dir[File.join(dir, "*.txt")].sort
abort "irb.rb: no session in #{dir}" if files.empty?
failed = files.reject do |file|
  input = File.read(file)
  want = got = nil
  Dir.mktmpdir do |home|
    want = session(CRUBY_IRB, input, home)
    got = session([fluxpinel, "--irb"], input, home)
  end
  ok = want == got
  puts "#{ok ? 'ok' : 'NG'} #{file}"
  unless ok
    puts "   status: irb #{want[1]}, fluxpinel #{got[1]}" unless want[1] == got[1]
    a = want[0].lines
    b = got[0].lines
    i = (0...[a.size, b.size].max).find { |n| a[n] != b[n] }
    if i
      puts "   first diff at line #{i + 1}:"
      puts "     irb: #{a[i].inspect}"
      puts "     fluxpinel: #{b[i].inspect}"
    end
  end
  ok
end
puts "#{files.size - failed.size}/#{files.size} passed"
exit(failed.empty? ? 0 : 1)
