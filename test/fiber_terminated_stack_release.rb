# Terminated fibers release their stacks immediately instead of waiting for GC.
# Retaining the dead Fiber objects keeps the collector from finalizing them, so
# without eager stack release these >8000 terminated fibers exhaust 32-bit
# virtual address space regardless of GC timing or worker count.
ENV["SPINEL_FIBER_STACK_CACHE"] = "4"

retained = []

# Sequential resume-to-completion
resumed = 0
5000.times do |i|
  f = Fiber.new { |x| Fiber.yield(x + 1); x + 2 }
  resumed += f.resume(i) + f.resume
  retained << f
end
p resumed

# Unborn and suspended Fiber#kill
killed_unborn = 0
500.times do
  f = Fiber.new { :never }
  f.kill
  killed_unborn += 1 unless f.alive?
  retained << f
end

killed_suspended = 0
500.times do
  ensured = false
  f = Fiber.new do
    begin
      Fiber.yield :mid
    ensure
      ensured = true
    end
  end
  f.resume
  f.kill
  killed_suspended += 1 if ensured && !f.alive?
  retained << f
end
p [killed_unborn, killed_suspended]

# Unhandled exception and Fiber#raise terminating a fiber
raised_body = 0
500.times do |i|
  f = Fiber.new { raise "boom #{i}" }
  begin
    f.resume
  rescue RuntimeError
    raised_body += 1 unless f.alive?
  end
  retained << f
end

raised_injected = 0
500.times do |i|
  f = Fiber.new { Fiber.yield(i) }
  f.resume
  begin
    f.raise(ArgumentError, "inj #{i}")
  rescue ArgumentError
    raised_injected += 1 unless f.alive?
  end
  retained << f
end
p [raised_body, raised_injected]

# Direct, chained, and resumed-fiber Fiber#transfer termination (with GC after return)
transferred = 0
500.times do |i|
  f = Fiber.new { |x| x * 2 }
  transferred += f.transfer(i)
  retained << f
end

chained = 0
500.times do |i|
  f2 = Fiber.new { |x| x + 3 }
  f1 = Fiber.new { |x| f2.transfer(x) }
  chained += f1.transfer(i)
  retained << f2
end

yield_transfer = 0
50.times do |i|
  outer = Fiber.new do
    inner1 = Fiber.new { |x| x + 10 }
    r1 = inner1.transfer(i)
    GC.start if (i % 10) == 0
    v = Fiber.yield(r1)
    inner2 = Fiber.new { |x| x + 20 }
    r2 = inner2.transfer(v)
    GC.start if (i % 10) == 0
    r1 + r2
  end
  y = outer.resume
  yield_transfer += outer.resume(y)
  retained << outer
end
p [transferred, chained, yield_transfer]

p [retained.size, retained.all? { |f| !f.alive? }]

# Multi-threaded Enumerator turnover
threads = 2.times.map do
  Thread.new do
    sum = 0
    3000.times do
      e = Enumerator.new { |y| 3.times { |k| y << k } }
      e.each { |v| sum += v }
    end
    sum
  end
end
p threads.map(&:value)
