# Thread.exit ends the current thread and Thread.kill(t) the thread t, as
# Thread#exit and Thread#kill do: the thread's ensure clauses run and its
# value is nil. On the main thread, Thread.exit and Thread.current.exit end
# the program as exit does, a SystemExit of status 0.
a = Thread.new { Thread.exit; :never }
p a.join.value
b = Thread.new { Thread.current.exit; :never }
p b.value
q = Queue.new
c = Thread.new { q.pop; :late }
sleep 0.01
p Thread.kill(c).equal?(c)
p c.value, c.alive?
d = Thread.new { Thread.kill(Thread.current); :never }
p d.value
e = Thread.new { [1, 2].each { |x| Thread.exit if x == 2 }; :never }
p e.value
def stop_here = Thread.exit
f = Thread.new { stop_here; :never }
p f.value
g = Thread.new do
  begin
    Thread.exit
  ensure
    puts "ensure ran"
  end
end
p g.value
p((Thread.kill(42) rescue $!.class))
[nil, true, false, 42].each { |v| p((Thread.kill(v) rescue $!.message)) }
begin
  Thread.current.exit
rescue SystemExit => ex
  p [ex.class, ex.status]
end
at_exit { puts "at_exit ran" }
begin
  Thread.exit
  puts "not reached"
ensure
  puts "main ensure"
end
puts "not reached either"
