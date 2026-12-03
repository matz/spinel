# A Hash made as `{}` that gets its entries only from replace / update /
# merge! called on a parenthesised sequence, or through a value that may be
# nil, takes its key and value kinds from the argument.
h = {}
p((0; h).replace({1 => 2}))
p h

k = {}
x = k
x = nil if ARGV.size > 99
p x.update({5 => 6})
p k

k2 = {}
x2 = k2
x2 = nil if ARGV.size > 99
p x2.replace({5 => 6})
p k2

k3 = {}
x3 = k3
x3 = nil if ARGV.size > 99
x3.merge!({a: 1.5})
x3.merge!(b: 2)
p k3

k4 = {}
x4 = k4
x4 = nil if ARGV.size > 99
x4.update({"s" => "t"})
x4["u"] = "v"
p k4

k5 = {}
x5 = k5
x5 = nil if ARGV.size > 99
x5.update({1.5 => 1})
p k5

g = { a: 1, b: 2 }
(0; g).transform_keys!({ a: :A, b: :B })
p g

m = {}
(0; m).update({3 => "c"})
(0; m).merge!({4 => "d"})
p m
