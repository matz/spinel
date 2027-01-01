# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# An offloaded call waits for its byte on a pipe from a free list. A fork
# child must not go on with the parent's free pipes: a call in one process
# would read the byte meant for a call in another, which then waits for good.
#
# The parent's one call leaves one free pipe. The holders each wait in a call
# that does not end, and the worker makes short calls beside them. On a shared
# pipe each holder can take one of the worker's bytes, and none writes one the
# worker could go on with. The 10 s only bound a failing run. The Mutex links
# the threaded runtime: without it an offloaded call runs in place, on no pipe.
module Calls
  ffi_source <<~C
    #include <unistd.h>
    long quick(long v) { usleep(1000); return v + 1; }
    long hold(long fd) { char c = 1; long n = write((int)fd, &c, 1); for (;;) pause(); return n; }
  C
  ffi_func :quick, [:long], :long, offload: true
  ffi_func :hold, [:long], :long, offload: true
end

HOLDERS = 8
LOCK = Mutex.new
LOCK.synchronize { Calls.quick(0) }
r, w = IO.pipe
holders = Array.new(HOLDERS) { fork { Calls.hold(w.fileno) } }
HOLDERS.times { r.readpartial(1) }

worker = fork do
  n = 0
  100.times { n = Calls.quick(n) }
  exit!(n == 100 ? 0 : 1)
end
done = nil
deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 10
until done || Process.clock_gettime(Process::CLOCK_MONOTONIC) > deadline
  done = Process.waitpid(worker, Process::WNOHANG)
  sleep 0.01 unless done
end
puts(done && $?.success? ? "the worker finished" : "the worker is stuck")

holders << worker unless done
holders.each { |pid| Process.kill(:KILL, pid) }
holders.each { |pid| Process.waitpid(pid) }
