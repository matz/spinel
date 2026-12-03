# Two threads with abort_on_exception end with an exception, the second
# as soon as the first is dead: main rescues the first, then the second,
# in the order the threads raised them. The second may be raised in the
# first one's rescue clause, so each rescue has one around it.
Thread.report_on_exception = false
gate = Queue.new
a = Thread.new { gate.pop; raise IOError, "from a" }
b = Thread.new { Thread.pass while a.alive?; raise ArgumentError, "from b" }
a.abort_on_exception = true
b.abort_on_exception = true
seen = []
begin
  begin
    gate << 1
    sleep 5
    seen << "none"
  rescue => e
    seen << [e.class, e.message]
  end
  sleep 5
  seen << "none"
rescue => e
  seen << [e.class, e.message]
end
p seen

# Three threads, each after the one before it.
gate = Queue.new
t1 = Thread.new { gate.pop; raise KeyError, "one" }
t2 = Thread.new { Thread.pass while t1.alive?; raise IndexError, "two" }
t3 = Thread.new { Thread.pass while t2.alive?; raise TypeError, "three" }
[t1, t2, t3].each { |t| t.abort_on_exception = true }
seen = []
begin
  begin
    begin
      gate << 1
      sleep 5
      seen << "none"
    rescue => e
      seen << [e.class, e.message]
    end
    sleep 5
    seen << "none"
  rescue => e
    seen << [e.class, e.message]
  end
  sleep 5
  seen << "none"
rescue => e
  seen << [e.class, e.message]
end
p seen
# (a thread's exception is raised in main before the thread is dead, so
# each is joined first; join raises the thread's exception again)
[a, b, t1, t2, t3].each do |t|
  begin
    t.join
  rescue StandardError
  end
end
p [a, b, t1, t2, t3].map(&:alive?)

# An exit in a thread, then an exception from an aborting thread: main
# rescues the SystemExit, and the exception is raised after it.
g = Queue.new
go = Queue.new
x = Thread.new { go.pop; g << 1; exit 3 }
y = Thread.new { g.pop; Thread.pass while x.alive?; raise IOError, "after exit" }
y.abort_on_exception = true
seen = []
begin
  begin
    go << 1
    sleep 5
  rescue SystemExit => e
    seen << [:exit, e.status]
  end
  sleep 5
  seen << "no raise"
rescue IOError => e
  seen << [e.class, e.message]
end
p seen

# Two raises wait for a sleeping main. It rescues the first and runs a
# loop with no wait in it; the second is raised no later than the sleep
# after the loop.
gate = Queue.new
main = Thread.main
w = Thread.new do
  gate.pop
  main.raise(IOError, "first")
  main.raise(ArgumentError, "second")
end
log = []
begin
  begin
    gate << 1
    sleep 5
  rescue IOError
    log << :first
    i = 0
    i += 1 while i < 3_000_000
  end
  sleep 5
  log << :after_sleep
rescue ArgumentError
  log << :second
end
w.join
p log

# An exception from an aborting thread, then an exit: the exception is
# raised first, and the SystemExit after it.
g = Queue.new
u = Thread.new { g.pop; raise IOError, "before exit" }
v = Thread.new { Thread.pass while u.alive?; exit 4 }
u.abort_on_exception = true
seen = []
begin
  begin
    g << 1
    sleep 5
  rescue IOError => e
    seen << [e.class, e.message]
  end
  sleep 5
  seen << "no exit"
rescue SystemExit => e
  seen << [:exit, e.status]
end
p seen
