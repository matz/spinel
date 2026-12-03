# Queue#pop, shift, deq and push, enq with keywords other than a literal
# `timeout: x` (a `**` source, another key) on a receiver that may be
# something else too (a local that may also hold nil, an Array or a Hash):
# the Queue reads the keywords, an Array takes the Hash as its count or as
# one more element, and a Hash's shift takes no argument.

def t
  p yield
rescue ArgumentError, ThreadError, TypeError, NoMethodError => e
  p [e.class, e.message]
end

q = Queue.new
q = nil if ARGV.size > 99
o0 = {timeout: 0}
of = {foo: 1}
oe = {}
t { q.pop(**o0) }
t { q.shift(**o0) }
t { q.deq(**o0) }
t { q.pop(false, **o0) }
t { q.pop(true, **o0) }
t { q.pop(**of) }
t { q.pop(timeout: 0, foo: 1) }
t { q.push(1, **o0) }
t { q.enq(2, **o0) }
t { q.push(3, false, **o0) }
t { q.push(4, **of) }
t { q.size }
q.push(5, **oe)
t { q.pop(**o0) }
t { q.pop(**o0) }

s = SizedQueue.new(1)
s = nil if ARGV.size > 99
t { s.push(1, **o0).class }
t { s.push(2, **o0) }
t { s.enq(3, true, **oe) }
s.push(4, **o0)
t { s.size }
t { s.pop(**o0) }
t { s.pop(**o0) }

a = [1, 2]
a = Queue.new if ARGV.size > 99
t { a.pop(**o0) }
t { a.shift(**o0) }
t { a.pop(true, **o0) }
t { a.push(3, **o0) }
a.push(4, **of)
t { a }
t { a.deq(**o0) }

h = {a: 1}
h = Queue.new if ARGV.size > 99
t { h.shift(**o0) }
t { h.shift(1, **o0) }
t { h.pop(**o0) }
