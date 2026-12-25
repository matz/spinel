# `sleep 0` gives the other threads a turn, as CRuby's does. On one worker
# it returned at once, and each of these threads stored and read its value
# before the next one ran.
ENV["SPINEL_WORKERS"] = "1"

def meet(start, slot, seen, n)
  Thread.new do
    start.pop
    slot[0] = n
    r = sleep 0
    seen << (slot[0] != n)
    r
  end
end

start = Queue.new
slot = [0]
seen = Queue.new
threads = (1..4).map { |n| meet(start, slot, seen, n) }
start.close   # wakes all four at once
p threads.map(&:value)
p 4.times.map { seen.pop }.any?

# from the main thread, and from a Fiber of a thread
p sleep(0)
p Thread.new { Fiber.new { sleep(0.0) }.resume }.value

# a #raise aimed at the thread is delivered in it
t = Thread.new do
  loop { sleep 0 }
rescue ArgumentError => e
  e.message
end
sleep 0
t.raise(ArgumentError, "woken")
p t.value
