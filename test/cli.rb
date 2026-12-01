# cli.rb -- run the cases of test/cli/cases.rb: each one runs the command
# line of fluxpinel, in test/cli, with the arguments and the stdin of the
# case.
#
# Usage: ruby test/cli.rb FLUXPINEL
#
# A case with no :out runs the same arguments under ruby, and passes when
# stdout and the exit status are the same. With err: true, stderr must be
# the same too, after "ruby:" at the start of a line reads "fluxpinel:". A
# case with :out (a Regexp) passes when stdout matches it and the status
# is :status (0 by default), and stderr matches :stderr (a Regexp) when the
# case has one. :env adds to the environment of the command. :as runs the
# command by another of its names (ruby, irb, xpin), a link beside
# FLUXPINEL.
# A case with :skip (a Regexp) is skipped when stdout matches it: the case
# says that this machine does not have what it needs. The last line counts
# the skipped cases.

require "open3"
require_relative "cli/cases"

fluxpinel = ARGV[0] or abort "usage: ruby test/cli.rb FLUXPINEL"
fluxpinel = File.expand_path(fluxpinel)
DIR = File.expand_path("cli", __dir__)

def run(cmd, args, stdin, env = {})
  Open3.capture3(env, cmd, *args, stdin_data: stdin || "", chdir: DIR)
end

skipped = 0
failed = CLI_CASES.reject do |c|
  args = c[:args]
  # :as is another name of the command: a link beside the binary
  name = c[:as] || "fluxpinel"
  cmd = c[:as] ? File.join(File.dirname(fluxpinel), c[:as]) : fluxpinel
  out, err, st = run(cmd, args, c[:stdin], c[:env] || {})
  why = nil
  if c[:skip]&.match?(out)
    skipped += 1
    puts "skip #{name} #{args.join(' ')}"
    puts "   #{err.strip}" unless err.empty?
    next true
  end
  if c[:out]
    want = c.fetch(:status, 0)
    why = "stdout #{out.inspect} does not match #{c[:out].inspect}" unless c[:out].match?(out)
    why ||= "status #{st.exitstatus}, not #{want}" unless st.exitstatus == want
    why ||= "stderr #{err.inspect} does not match #{c[:stderr].inspect}" if c[:stderr] && !c[:stderr].match?(err)
  else
    rout, rerr, rst = run("ruby", args, c[:stdin], c[:env] || {})
    rerr = rerr.gsub(/^ruby:/, "fluxpinel:")
    why = "stdout: ruby #{rout.inspect}, fluxpinel #{out.inspect}" unless rout == out
    why ||= "status: ruby #{rst.exitstatus}, fluxpinel #{st.exitstatus}" unless rst.exitstatus == st.exitstatus
    why ||= "stderr: ruby #{rerr.inspect}, fluxpinel #{err.inspect}" if c[:err] && rerr != err
  end
  puts "#{why ? 'NG' : 'ok'} #{name} #{args.join(' ')}#{c[:stdin] ? ' < stdin' : ''}"
  puts "   #{why}" if why
  # the status and the stderr of a failed case: a signal that ended the
  # process shows in the status, and a require that failed names what is
  # missing
  puts "   #{st.inspect.sub(/pid \d+ /, '')}" if why
  puts "   stderr #{err.inspect}" if why && !err.empty?
  !why
end
puts "#{CLI_CASES.size - failed.size}/#{CLI_CASES.size} passed#{skipped > 0 ? " (#{skipped} skipped)" : ''}"
exit(failed.empty? ? 0 : 1)
