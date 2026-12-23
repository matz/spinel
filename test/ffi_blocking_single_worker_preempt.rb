# spinel: not-cruby
# SPINEL_WORKERS=1: the main thread runs its own code beside a runnable
# thread, so the monitor asks it for a timeslice. The signal that carries the
# request must not reach a blocking call: usleep would return -1 with EINTR.
ENV["SPINEL_WORKERS"] = "1"
module C
  ffi_func :usleep, [:uint32], :int, blocking: true
end
stop = false
t = Thread.new { Thread.pass until stop }
bad = 0
40.times { bad += 1 unless C.usleep(30_000) == 0 }
20_000.times { |i| bad += 1 unless C.usleep(i % 500 == 0 ? 15_000 : 0) == 0 }
stop = true
t.join
puts "bad=#{bad}"
