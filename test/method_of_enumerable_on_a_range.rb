# A Range's Method of a name Enumerable gives it (inject, map, each_slice):
# the builtin table holds Range's own methods only, so the capture found
# none and raised NameError. each_with_object was no name of Enumerable's
# list, for an Array's or a Hash's Method too.
r = 1..4
m = r.method(:inject)
p m.owner
p m.arity
p m.call(:+)
p m.call(10) { |s, x| s + x }
p r.method(:map).call { |x| x * 2 }
p r.method(:each_slice).call(2).to_a
p r.method(:sum).call
p r.method(:min).call
p (1..).method(:first).call(3)
p (1...4).method(:each_with_object).call([]) { |x, a| a << x * x }
p [1, 2].method(:each_with_object).call([]) { |x, a| a << x }
p({a: 1}.method(:each_with_object).call([]) { |(k, v), a| a << k })
