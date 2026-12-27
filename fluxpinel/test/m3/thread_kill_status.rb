# In the ensure blocks of a killed thread, status is "aborting" and $! is nil,
# by which a transaction knows to roll back.
def watch(label)
  yield
rescue Exception => e
  puts "#{label}: rescued #{e.class}"
  raise
ensure
  puts "#{label}: #{Thread.current.status} #{$!.inspect} #{e.inspect}"
end

ready = Queue.new

killed = Thread.new { watch("outer") { watch("inner") { ready.push(1); sleep } } }
ready.pop
killed.kill
killed.join
p killed.status, killed.alive?

itself = Thread.new { watch("self") { Thread.current.kill } }
itself.join
p itself.status

raised = Thread.new { watch("raise") { ready.push(1); sleep } }
raised.report_on_exception = false
ready.pop
raised.raise(ArgumentError, "stop")
p((raised.join rescue $!.message), raised.status)

fine = Thread.new { watch("fine") { 1 } }
fine.join
p fine.status

fiber = Fiber.new { watch("fiber") { Fiber.yield } }
fiber.resume
fiber.kill
p fiber.alive?, Thread.current.status
