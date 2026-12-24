# A subclass instance where the program also has a plain queue: arguments,
# instance variables, narrowing, patterns, containers and method objects.
class T < Queue; def tag = :t; end
class L < SizedQueue; def push(x, *) = super([x]); end
def feed(q, v) = q.push(v)
def drain(q) = q.pop
def both(q) = (q << 1; q.enq(2); [q.pop, q.shift, q.size])
def nar(q)
  if q.is_a?(Queue)
    q.push(7); q << 8
    [q.pop, q.deq, q.length, q.empty?]
  else :no end
end
def cas(q)
  case q
  when Queue then q << :c; q.pop
  when nil then :nil
  end
end
class Pool
  attr_accessor :queue
  def initialize(big) = @queue = big ? Queue.new : T.new
  def post(x) = (@queue << x; self)
  def take = @queue.pop
  def len = @queue.length
  def shut = @queue.close
end
class Only
  def initialize = @queue = Queue.new
  attr_writer :queue
  def run = (@queue.push(5); [@queue.size, @queue.pop, @queue.num_waiting])
end
qs = [Queue.new, T.new, SizedQueue.new(3), L.new(3)]
qs.each { |q| feed(q, 1); p drain(q); p both(q); p nar(q); p cas(q) }
p nar(3), cas(nil)
[true, false].each { |b| w = Pool.new(b); w.post(1).post("x"); p w.len, w.take, w.take, w.shut.class; p w.take }
o = Only.new; p o.run; o.queue = T.new; p o.run
x = Queue.new; p both(x); x = T.new; p both(x), x.tag
[Queue.new, T.new].each { |q| [1, 2].each(&q.method(:push)); m = q.method(:pop); p m.call, m.call, q.size }
a = [T.new, 1, "s", Queue.new]; a.each { |v| v << 1 if v.is_a?(Queue) }; p a.map { |v| v.is_a?(Queue) ? v.size : v }
h = { a: T.new, b: Queue.new }; h.each_value { |v| v.push(3) }; p h.values.map(&:pop)
%i[push << enq].each { |m| [T.new, Queue.new].each { |q| q.send(m, 4); p q.public_send(:pop) } }
p [Queue.new, T.new].map { |q| q.push(1).class }
p qs.map { |q| q.pop(timeout: 0) }
p qs.map { |q| begin; q.pop(true); rescue ThreadError => e; e.message; end }
class T2 < Queue; end
class S < SizedQueue; def initialize = super(2); end
class S2 < S; def two = 2; end
a = [T.new, 1, S.new, Queue.new, SizedQueue.new(1), S2.new, nil]
p a.grep(Queue).size, a.grep(SizedQueue).size, a.any?(T2), a.count { |x| Queue === x }, a.partition { |x| x.is_a?(SizedQueue) }.map(&:size)
a.each { |x| r = case x; in SizedQueue then :s; in Queue then :q; in Integer then :i; else :n; end; p r }
St = Struct.new(:q); s = St.new(T.new); s.q << 1; p s.q.pop, s.q.class
Thread.new(T.new) { |x| x << 5; p x.pop }.join
p a.map { |x| x.respond_to?(:pop) }, a.map { |x| x.class.name }
p [T.new([3]), Queue.new([4])].map(&:pop), [T.new([3]), Queue.new([4])].sum(&:size)
def m(q = T.new) = q.empty?
p m, m(Queue.new([1])), S2.new.two, S2.new.max
x = rand < 2 ? T.new([1]) : nil; p x&.pop, x.nil?
x = [T.new([[1, 2]])].first; b, c = x.pop; p b, c
f = Fiber.new { |q| q << 1; Fiber.yield q.size; q.size }; q = T.new; p f.resume(q), f.resume
$g = T.new; $g << :g; p $g.pop; @i = S.new; @i.push(1); p @i.size
p T.new.then { |z| z << 1; z.size }, T.new.tap { |z| z << 1 }.size
l = ->(z) { z.push(3).pop }; p l.(T.new), l.(Queue.new)
