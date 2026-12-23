# Hash#update / #merge! with several hash arguments folds each in order and
# returns the receiver (a value the caller can use, not nil).
p({ a: 1 }.update({ b: 2 }, { c: 3 }))
h = { x: 1 }
r = h.merge!({ y: 2 }, { z: 3 })
p r
p h.equal?(r)

# An empty {} literal among the arguments adds nothing; it no longer makes
# the call a NoMethodError on a receiver of another variant.
g = { a: 1 }
p g.update({ b: 2 }, {})
p g.update({}, { c: 3 })
p g.update({}, {})
s = { "a" => 1 }
p s.update({}, { "b" => 2 }, {})
