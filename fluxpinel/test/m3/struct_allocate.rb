# allocate of a Struct class and of a Data class: an instance whose members
# are nil, with no call of initialize.
Pair = Struct.new(:a, :b) do
  def initialize(*) = raise("initialize ran")
end
s = Pair.allocate
p s, s.a, s.to_a, s.members, s == Pair.allocate
s.a = 4
s["b"] = 5
p s, s.frozen?

class Sub < Pair
  def sum = a + b
end
t = Sub.allocate
t[:a] = 1
t[1] = 2
p t, t.sum

begin
  Pair.allocate(1)
rescue ArgumentError => e
  puts e.message
end

Point = Data.define(:x, :y)
d = Point.allocate
p d.class, d.is_a?(Data)
