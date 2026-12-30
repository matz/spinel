# spinel: gc-stress
# Threaded IO.select with sub-millisecond and multi-million second timeouts.

Thread.new {}.join

def now
  Process.clock_gettime(Process::CLOCK_MONOTONIC)
end

def check_wait(label)
  t0 = now
  ok = true
  10.times do
    res = yield
    ok = false unless res.nil?
  end
  elapsed = now - t0
  puts "#{label}: nil=#{ok} waited=#{elapsed >= 0.0015}"
end

r1, w1 = IO.pipe
r2, w2 = IO.pipe

check_wait("mt select nil") { IO.select(nil, nil, nil, 0.0002) }
check_wait("mt select one") { IO.select([r1], nil, nil, 0.0002) }
check_wait("mt select two") { IO.select([r1, r2], nil, nil, 0.0002) }
check_wait("mt wait_readable") { r1.wait_readable(0.0002) }

puts "mt zero two: #{IO.select([r1, r2], nil, nil, 0.0).inspect}"

# Multi-fd select with a timeout above INT_MAX milliseconds parks and wakes.
t = Thread.new do
  sleep 0.01
  w2.write("x")
end
res = IO.select([r1, r2], nil, nil, 5_000_000)
t.join
puts "mt large two: #{res[0].length} #{res[0][0].equal?(r2)}"

r1.close
w1.close
r2.close
w2.close
