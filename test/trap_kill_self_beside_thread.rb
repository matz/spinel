# A signal main sends its own process runs the trap's block before the `kill`
# returns, in a program with threads too, and a raise in the block leaves
# from the `kill`.
n = 0
trap(:USR1) { n += 1 }
q = Queue.new
t = Thread.new { q.pop }
5.times { Process.kill(:USR1, $$); print n, " " }
puts
q << 1
p t.value

trap(:USR1) { raise "from trap" }
t = Thread.new { Thread.pass; :t }
begin
  Process.kill(:USR1, $$)
  puts "not reached"
rescue => e
  p e.message
end
p t.value
begin
  Process.kill(:USR1, $$)
rescue => e
  p e.message
end

a = []
t = Thread.new { Thread.pass; :t }
trap(:USR2) { a << :two_in; Process.kill(:USR1, $$); a << :two_out }
trap(:USR1) { a << :one }
Process.kill(:USR2, $$)
p a
Process.kill(:USR1, $$)
p a, t.value

n = 0
trap(:USR1) { n += 1 }
ts = 4.times.map { |i| Thread.new { 200.times { "a" * 100 } } }
200.times { Process.kill(:USR1, $$) }
p n
ts.each(&:join)
p n

# a signal the block sends runs on main too, before main goes on
bad = 0
t = Thread.new { sleep 0.05; :t }
a = []
trap(:USR1) { a << 1 }
trap(:USR2) { a << 2; Process.kill(:USR1, $$); a << 3 }
200.times { a.clear; Process.kill(:USR2, $$); bad += 1 if a != [2, 3, 1] }
trap(:USR2) { a << 2; Process.kill(:USR1, $$); raise "x" }
200.times { a.clear; begin; Process.kill(:USR2, $$); rescue => e; a << e.message; end; bad += 1 if a != [2, 1, "x"] }
p bad, t.value
