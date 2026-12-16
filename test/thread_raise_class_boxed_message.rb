# Thread#raise and Fiber#raise with an exception class and a message
# that is not a String known at compile time.
Thread.report_on_exception = false
m = ["m", 1][0]
t = Thread.new { sleep 5 }
t.raise(RuntimeError, m)
p((t.join rescue $!.message))
m2 = "m2"
m2 = 1 if ARGV.size > 99
t = Thread.new { sleep 5 }
t.raise(RuntimeError, m2, [])
p((t.join rescue $!.message))
t = Thread.new { sleep 5 }
t.raise(RuntimeError, 5)
p((t.join rescue $!.message))
t = Thread.new { sleep 5 }
t.raise(RuntimeError, "plain")
p((t.join rescue $!.message))
m3 = ["from a thread", 1][0]
th = Thread.new { Thread.main.raise(RuntimeError, m3) }
begin
  th.join
  sleep 1
rescue => e
  p e.message
end
f = Fiber.new { Fiber.yield 1 }
f.resume
p((f.raise(ArgumentError, m) rescue $!.message))
