# Threads that wait on an instance of a Queue subclass: wakeups, close,
# kill, raise, collection, and the deadlock error.
class T < Queue; def initialize = (super; @seen = 0); def pop(*) = (@seen += 1; super); attr_reader :seen; end
class B < SizedQueue; end
q = T.new; out = Queue.new
ws = 4.times.map { Thread.new { while (v = q.pop) do out << v * 2 end; :done } }
200.times { |i| q << i }
q.close
p ws.map(&:value), out.size; s = 0; s += out.pop until out.empty?; p s
b = B.new(2); t = Thread.new { 50.times { |i| b.push("s#{i}") }; b.close }
r = []; while (v = b.pop) do r << v end; t.join; p r.size, r.last
w = T.new; t = Thread.new { w.pop }; Thread.pass until w.num_waiting == 1; GC.start; p w.num_waiting; w << [1, "x"]; p t.value, w.num_waiting
t = Thread.new { w.pop }; Thread.pass until w.num_waiting == 1; t.kill; t.join; p w.num_waiting
t = Thread.new { begin; w.pop; rescue RuntimeError => e; e.message; end }; Thread.pass until w.num_waiting == 1; t.raise("hey"); p t.value
2000.times { |i| x = T.new; x << "a#{i}" * 3 if i.odd?; x << [i] if i % 3 == 0 }; GC.start
k = 100.times.map { |i| x = T.new; x << "v#{i}"; x }; GC.start; p k.sum { |x| x.pop.size }
begin
  T.new.pop
rescue Exception => e
  p e.class, e.message.lines.first.chomp
end
