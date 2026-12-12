# program.rb -- run a kernel that is the whole program (KERNEL_PROGRAM=1)
# and compare with CRuby.
#
# Usage: ruby test/program.rb BINARY KERNEL.rb
#
# Each case is the arguments of one run. CRuby runs KERNEL.rb with
# kernel/fluxpinel_cruby.rb for the answer. A case passes when stdout and
# the exit status are the same, with and without the stress of the
# collector. stderr is not compared: the two report an uncaught exception in
# different words.

require "open3"

binary, kernel = ARGV
abort "usage: ruby test/program.rb BINARY KERNEL.rb" if binary.nil? || kernel.nil?
binary = File.expand_path(binary)
cruby = ["ruby", "--enable-frozen-string-literal", "-r", File.expand_path("../kernel/fluxpinel_cruby.rb", __dir__),
         File.expand_path(kernel)]
STRESS = { "SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1" }

CASES = [[], %w[x y], %w[deep], %w[threads], %w[thread], %w[session], %w[raise], %w[exit]]

def run(env, *cmd)
  out, err, st = Open3.capture3(env, *cmd)
  [[out, st.exitstatus], err]
end

runs = CASES.product([{}, STRESS])
failed = runs.reject do |args, env|
  want, = run({}, *cruby, *args)
  got, err = run(env, binary, *args)
  ok = want == got
  puts "#{ok ? 'ok' : 'NG'} program #{args.join(' ')}#{env.empty? ? '' : ' (GC stress)'}"
  unless ok
    puts "   want #{want.inspect}"
    puts "   got  #{got.inspect}"
    puts "   stderr #{err.inspect}" unless err.empty?
  end
  ok
end
puts "#{runs.size - failed.size}/#{runs.size} passed"
exit(failed.empty? ? 0 : 1)
