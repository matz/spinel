# Thread#abort_on_exception, Thread#abort_on_exception=, and the Thread
# class methods of the same names. A thread with the flag set raises its
# exception in the main thread.
t = Thread.new { 1 }
p t.abort_on_exception
t.abort_on_exception = true
p t.abort_on_exception
p t.value
p (t.abort_on_exception = false)
p t.abort_on_exception

q = Queue.new
t = Thread.new { q.pop; raise ArgumentError, "from thread" }
t.report_on_exception = false
t.abort_on_exception = true
begin
  q << 1
  sleep 5
  puts "main was not interrupted"
rescue ArgumentError => e
  puts "main rescued #{e.class}: #{e.message}"
end
# (the exception is raised in main before the thread is dead: joined first)
begin
  t.join
rescue ArgumentError
end
p t.status

p Thread.abort_on_exception
Thread.abort_on_exception = true
p Thread.abort_on_exception
q = Queue.new
t = Thread.new { q.pop; raise IOError, "from default" }
t.report_on_exception = false
p t.abort_on_exception
begin
  q << 1
  sleep 5
  puts "main was not interrupted"
rescue IOError => e
  puts "main rescued #{e.class}: #{e.message}"
end
p (Thread.abort_on_exception = false)
p Thread.abort_on_exception

# The flag is off: the exception waits for join.
q = Queue.new
t = Thread.new { q.pop; raise KeyError, "kept" }
t.report_on_exception = false
q << 1
sleep 0.05
begin
  t.join(5)
rescue KeyError => e
  puts "join raised #{e.class}: #{e.message}"
end

# A Thread read from a mixed Array.
t = Thread.new { 2 }
box = [t, 1]
box[0].abort_on_exception = true
p box[0].abort_on_exception
p t.abort_on_exception
p t.value
p Thread.current.abort_on_exception
p t.respond_to?(:abort_on_exception)
p t.respond_to?(:abort_on_exception=)

# The value of the assignment is the value given, and its truth sets the flag.
p(t.abort_on_exception = 1)
p t.abort_on_exception
p(t.abort_on_exception = nil)
p t.abort_on_exception
p(Thread.abort_on_exception = "x")
p Thread.abort_on_exception
p(Thread.abort_on_exception = false)
p(box[0].abort_on_exception = :s)
p(t.report_on_exception = 2)
p t.report_on_exception
p(Thread.report_on_exception = nil)
p Thread.report_on_exception
x = (t.report_on_exception = false)
p x
