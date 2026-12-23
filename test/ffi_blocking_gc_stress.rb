# spinel: not-cruby
# Many threads make short blocking FFI calls while allocating, so
# collections run while workers enter and leave the world. Every thread checks
# that its own strings survived.
module C
  ffi_func :usleep, [:uint32], :int, blocking: true
end
def work(id, rounds)
  bad = 0
  keep = []
  rounds.times do |i|
    s = "t#{id}-#{i}-" + ("x" * (i % 40))
    keep << s
    # a preemption signal must not break the call off (EINTR)
    bad += 1 unless C.usleep(i % 97 == 0 ? 200 : 0) == 0
    bad += 1 unless s == "t#{id}-#{i}-" + ("x" * (i % 40))
    if keep.size == 50
      keep.each_with_index { |k, j| bad += 1 unless k.start_with?("t#{id}-#{i - 49 + j}-") }
      keep = []
    end
  end
  bad
end
threads = (0...16).map { |id| Thread.new { work(id, 4000) } }
# The main thread allocates and collects too.
20.times { Array.new(2000) { |i| "m#{i}" }; GC.start }
puts "bad=#{threads.map(&:value).sum}"
