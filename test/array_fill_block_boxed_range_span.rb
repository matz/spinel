# Array#fill with a block and a span held in a value of more than one
# kind: a Range there is the span to fill, as a Range written in place is,
# and an Integer the start.

p [1, 2, 3, 4, 5, 6].fill([-4..4, 1][0]) { |i| i * 10 }
p [1, 2, 3, 4, 5, 6].fill([1...3, 1][0]) { |i| -i }
p [1, 2, 3].fill([1.., 1][0]) { |i| i + 7 }
p [1, 2, 3].fill([..1, 1][0]) { |i| i + 7 }
p [1, 2, 3].fill([2..4, 1][0]) { |i| i }
p [1, 2, 3, 4].fill([1.5..2.5, 1][0]) { |i| 0 }
p [1, 2, 3, 4].fill([2, 1..2][0]) { |i| i * 3 }
p [1, 2, 3, 4].fill([-1, 1..2][0]) { |i| 9 }
p [1, 2, 3, 4].fill([nil, 1..2][0]) { |i| 8 }
p((([1, 2].fill([-5..1, 1][0]) { |i| i }) rescue $!))
p [1, 2, 3].fill(0, [1..1, 1][0])
p((([1, 2, 3].fill(0, [1..1, 1][0], 1)) rescue $!))

def id(v) = v
id("x") if ARGV.size > 99
a = [1, 2, 3, 4, 5]
id(a).fill([1..2, 1][0]) { |i| i * 100 }
p a
s = %w[a b c d]
p s.fill([2.., 1][0]) { |i| "z#{i}" }
