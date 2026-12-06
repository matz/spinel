# A map whose block answers a number through `next v` and nil at its tail
# collects the number and the nil: the tail is a nil literal or a call to a
# method that answers nil, and the next's value is an Integer or a Float.

def done = nil
def done_at(x) = (x > 100 ? nil : nil)

p([1, 2].map { |e| next e * 2 if e > 1; nil })
p([1, 2].map { |e| next e * 2 if e > 1; done })
p([1.5, 2.5].map { |e| next e * 2 if e > 2; done })
p([1, 2, 3].collect { |e| next e if e.odd?; done_at(e) })
p((1..3).map { |e| next e if e > 1; done })
p((1..4).step(1).map { |e| next e if e > 2; done })
p(3.times.map { |e| next e if e > 1; done })
p([1, 2, 3].map { |e| next e if e > 1; puts "tail #{e}" })
p([[1, 2], [3, 4]].map { |a, b| next a + b if a > 1; done })
p([3, 4].map { |e| next e * 2 if e > 3; nil }.sum { |x| x || 100 })

# a Hash's map, whose values hold no nil of their own
p({a: 1, b: 2}.map { |k, v| next v.to_f if v > 1; done })
p({a: 1, b: 2}.map { |k, v| next v.to_f if v > 1; nil })
p({a: 1, b: 2}.map { |k, v| next nil if v > 1; v.to_f })
# (and a value with a nil of its own, a method's or a lambda's)
def low(k) = (k > 1 ? nil : k)
bm = method(:low)
p({a: 1, b: 2}.map { |_, k| bm.call(k) })
short = ->(x) { x.size > 1 ? nil : x.size }
p({a: [1], b: [1, 2]}.map { |_, v| short.call(v) })

# ... with another Hash's map or select inside the block
h = {a: 1, b: 2}
g = {x: 1}
p h.map { |k, v| g.map { |q, w| w }; v > 1 ? v.to_f : nil }
p h.map { |k, v| g.select { |q, w| w > 5 }; next nil if v < 2; v.to_i }
p h.select { |k, v| g.select { |q, w| w > 5 }; next nil if v < 2; v.to_f }
p({a: 1, b: 2, c: 3}.map { |k, v| next v.to_f if v > 1; g.select { |q, w| w > 5 }; nil })

# map.with_index: a nil literal tail too
p([1, 2, 3].map.with_index { |e, i| next e + i if e.odd?; nil })
p([1, 2, 3].map.with_index { |e, i| next e + i if e.odd?; done })
p([1.0, 2.0].map.with_index { |e, i| next e + i if e > 1; done })
p([1, 2, 3].map.with_index(1) { |e, i| next e * i if e > 1; done_at(e) })
