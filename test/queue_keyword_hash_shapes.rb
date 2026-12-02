# Queue#pop, shift and deq and SizedQueue#push and enq with a keyword hash
# other than a literal `timeout: x`: a `**` source, another key, two keys.

def t
  p yield
rescue ArgumentError, ThreadError, TypeError => e
  p [e.class, e.message]
end

def one = Queue.new.tap { |q| q << 1 }
def room = SizedQueue.new(1)
def full = SizedQueue.new(1).tap { |q| q << 1 }
def s(x) = (puts "s #{x.inspect}"; x)
def kw(**o) = o

o0 = {timeout: 0}
oe = {}
of = {foo: 1}
off = {foo: 1, bar: 2}
os = {"timeout" => 0}

# pop
t { Queue.new.pop(**o0) }
t { Queue.new.shift(**o0) }
t { Queue.new.deq(**o0) }
t { Queue.new.pop(**kw(timeout: 0.01)) }
t { Queue.new.pop(false, **o0) }
t { Queue.new.pop(timeout: 5, **o0) }
t { Queue.new.pop(**{timeout: -1}) }
t { one.pop(**oe) }
t { one.pop(**{timeout: nil}) }
t { one.pop(true, **oe) }
t { Queue.new.pop(true, **oe) }
t { one.pop(**of) }
t { one.pop(**off) }
t { one.pop(**os) }
t { one.pop(**{1 => 2}) }
t { one.pop(foo: 1) }
t { one.pop(foo: 1, bar: 2) }
t { one.pop(timeout: 0, foo: 1) }
t { one.pop("timeout" => 1) }
t { one.pop(true, foo: 1) }
t { one.pop(true, **o0) }
t { one.pop(true, timeout: 1, foo: 2) }
t { one.pop(**o0, **of) }
t { Queue.new.pop(**{timeout: "x"}) }

# push on a SizedQueue
t { full.push(2, **o0) }
t { full.enq(2, **o0) }
t { full.push(2, false, **o0) }
t { full.push(2, **oe, timeout: 0) }
t { room.push(2, **oe).size }
t { room.push(2, **{timeout: nil}).size }
t { room.push(2, **o0).size }
t { room.push(2, true, **oe).size }
t { full.push(2, true, **oe) }
t { room.push(2, **of) }
t { room.push(2, **off) }
t { room.push(2, **os) }
t { room.push(2, foo: 1) }
t { room.push(2, foo: 1, bar: 2) }
t { room.push(2, timeout: 0, foo: 1) }
t { room.push(2, true, foo: 1) }
t { full.push(2, true, **o0) }
x = room
t { x.push(2, **o0).equal?(x) }
t { x.push(3, **o0) }

# push on a Queue takes one argument
t { one.push(2, **oe).size }
t { one.enq(2, **oe).size }
t { one.push(2, **o0) }
t { one.push(2, **of) }
t { one.push(2, foo: 1) }
t { one.push(2, true, **o0) }

# the receiver and the arguments run in source order
q = one
t { q.pop(s(false), a: s(3), **s(o0)) }
z = room
t { z.push(s(1), s(false), a: s(3), b: s(4)) }

pq = one
t { pq.push(s(2), a: s(3), **s(o0)) }
nk = {"timeout\0x".to_sym => 0}
t { one.pop(**nk) }
t { 2.5.round(**{"half\0x".to_sym => :even}) }
t { Queue.new.pop("timeout\0x": 0) }
t { one.pop("timeout\0": 0) }
t { one.pop(timeout: 0, "timeout\0": 0) }
t { full.push(2, "timeout\0x": 0) }
t { 1.0.round(:"half\0x" => :up) }
t { 2.5.round("half\0": :even) }
t { 2.5.round(half: :even, "half\0": :up) }
t { 2.5.round("a\0b": 1) }

# keywords passed on by a method
class Box
  def initialize = @q = Queue.new
  def take(**o) = @q.pop(**o)
  def put(x, **o) = @q.push(x, **o)
end
b = Box.new
t { b.take(timeout: 0) }
t { b.put(7).size }
t { b.take }
t { b.take(foo: 1) }

# a timed pop and a timed push woken by another thread
def blocked(q)
  deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 5
  until q.num_waiting == 1
    return puts("worker did not block") if Process.clock_gettime(Process::CLOCK_MONOTONIC) > deadline
    sleep 0.001
  end
end
w = Queue.new
th = Thread.new { w.pop(**{timeout: 5}) }
blocked(w)
w.push(9, **oe)
p th.join(5).value
f = full
th = Thread.new { f.push(2, **{timeout: 5}).size }
blocked(f)
p f.pop, th.join(5).value

# a key is listed by its inspect, and the list has each key
big = {a: 1, b: 2, c: 3, d: 4, e: 5, f: 6, g: 7, h: 8, i: 9, j: 10}
qk = {"a b": 1}
t { one.pop("foo bar": 1) }
t { one.pop(**qk) }
t { one.pop(**big) }
t { one.pop(a: 1, b: 2, c: 3, d: 4, e: 5, f: 6, g: 7, h: 8, i: 9, j: 10) }
t { room.push(1, "foo bar": 1, "x=": 2, nil => 3, 1.5 => 4) }
t { room.push(1, **big, timeout: 0) }

# same for round's half:
t { 1.5.round(half: :even, "a b": 1) }
t { 1.5.round(**qk) }
t { 2.5.round(**big) }
t { 2.5.round(**{half: :even}) }
t { 1.5.round(a: 1, b: 2, c: 3, d: 4, e: 5, f: 6, g: 7, h: 8, i: 9, j: 10) }

# a Struct or Data keyword with a NUL byte is another key than the member
KS = Struct.new(:a, keyword_init: true)
KD = Data.define(:a)
t { KS.new("a\0": 1) }
t { KS.new(a: 1, "a\0x": 2) }
t { KS.new("b\0c": 1, z: 2) }
t { KD.new("a\0": 1) }
t { KD.new(a: 1, "a\0x": 1) }
t { KD.new(a: 1, "b\0": 1, "c d": 2) }
t { "a\nb".lines("chomp\0": true) }
