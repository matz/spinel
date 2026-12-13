require "delegate"

s = SimpleDelegator.new({ a: 1, b: 2 })
p s[:a]
s[:c] = 4
s[:a] = 99
p s.values, s.keys

a = SimpleDelegator.new([1, 2, 3, 4])
a[0] = 10
a[1, 2] = [20, 30]
p a.to_a
