# spinel: gc-stress
# Positive sub-millisecond timeouts wait for at least 1 ms.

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
r3, w3 = IO.pipe

# Fill w3 so wait_writable blocks until timeout.
chunk = "x" * 4096
loop do
  break if w3.write_nonblock(chunk, exception: false) == :wait_writable
end

check_wait("select nil") { IO.select(nil, nil, nil, 0.0002) }
check_wait("select one") { IO.select([r1], nil, nil, 0.0002) }
check_wait("select two") { IO.select([r1, r2], nil, nil, 0.0002) }
check_wait("select err") { IO.select([r1], nil, [r1], 0.0002) }
check_wait("wait_readable") { r1.wait_readable(0.0002) }
check_wait("wait_writable") { w3.wait_writable(0.0002) }
check_wait("wait mask") { r1.wait(IO::READABLE, 0.0002) }

# Zero timeout remains a non-blocking peek.
puts "zero nil: #{IO.select(nil, nil, nil, 0.0).inspect}"
puts "zero one: #{IO.select([r1], nil, nil, 0.0).inspect}"
puts "zero readable: #{r1.wait_readable(0.0).inspect}"
puts "zero writable: #{w3.wait_writable(0.0).inspect}"

# Ready handles return immediately with a sub-millisecond timeout.
w1.write("a")
sel = IO.select([r1], nil, nil, 0.0002)
puts "ready select: #{sel[0].length} #{sel[0][0].equal?(r1)}"
puts "ready readable: #{r1.wait_readable(0.0002).equal?(r1)}"
puts "ready large: #{IO.select([r1], nil, nil, 5_000_000)[0][0].equal?(r1)}"

r1.close
w1.close
r2.close
w2.close
r3.close
w3.close
