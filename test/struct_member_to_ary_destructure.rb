# A Struct member named to_ary is the conversion a multiple assignment and a
# block of several parameters ask for: its value (an Array) is taken apart,
# and nil keeps the struct as the one element.

S = Struct.new(:to_ary)
s = S.new([5, 6])
x, y = s
p [x, y]
q, *r = S.new([1, 2, 3])
p [q, r]
a, b = S.new
p [a, b]
[S.new([7, 8])].each { |m, n| p [m, n] }
[[0, S.new([9, 10])]].each { |i, (m, n)| p [i, m, n] }

s.to_ary = [3, 4]
c, d = s
p [c, d]
p s.to_ary
p S.members
p s.respond_to?(:to_ary)
p Array.try_convert(s)
p s

class Pair < Struct.new(:to_ary, :tag); end
e, f = Pair.new([:l, :r], :t)
p [e, f]
