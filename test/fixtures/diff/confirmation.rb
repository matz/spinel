# The first Spinel run differs from CRuby; only the confirmation run fails.
# diff-test gives each invocation a private TMPDIR, and checks both the
# classification and the report of the second run's signal or timeout.
#
# The --timeout diff-test passes bounds the first run too, and the first
# launch of a freshly linked binary waits for the system's check of the new
# executable: on macOS that takes several seconds when many fresh binaries
# start at once, as they do under the gate. So diff-test allows 15 seconds,
# and the sleep below is longer than that, not just longer than a second.
require "tmpdir"

if RUBY_ENGINE == "ruby"
  puts "reference"
else
  marker = File.join(Dir.tmpdir, "diff-confirmation-" + ARGV[0])
  if File.exist?(marker)
    File.delete(marker)
    if ARGV[0] == "crash"
      Process.kill("KILL", Process.pid)
    else
      sleep 60
    end
  else
    File.write(marker, "first run")
    puts "spinel"
  end
end
