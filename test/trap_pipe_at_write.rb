# The SIGPIPE of a write to a pipe whose reader is closed runs its trap proc
# in the write, before Errno::EPIPE, and a proc that raises raises in place
# of Errno::EPIPE.
trap("PIPE") { puts "trap" }
r, w = IO.pipe
r.close
p((w.syswrite("c") rescue $!.class))
puts "after syswrite"
p((w.write("d") rescue $!.class))
puts "after write"
trap("PIPE") { raise "boom" }
p((w.syswrite("e") rescue $!))
# a trap proc that starts the first thread, which ends a later sleep with wakeup
$main = Thread.current
trap("PIPE") do
  Thread.new do
    # (a wakeup before main sleeps is dropped: wait, bounded, for main to sleep)
    200.times { break if $main.status == "sleep"; sleep 0.01 }
    puts "main never slept" unless $main.status == "sleep"
    $main.wakeup
  end
end
w.syswrite("f") rescue nil
t0 = Process.clock_gettime(Process::CLOCK_MONOTONIC)
sleep 5
p((Process.clock_gettime(Process::CLOCK_MONOTONIC) - t0) < 4)
