# A Struct's blockless each_pair and each_with_index walk its members, also
# where the program gives the Struct a to_h or a to_a of its own.
S = Struct.new(:a, :b) do
  def to_h = {z: 1}
  def to_a = [:no]
end
s = S.new(1, 2)
p s.each_pair.to_a
p s.each_pair.next
e = s.each_pair
p e.next, e.next, e.size
p s.each_pair.with_index.to_a
p s.each_pair.map { |k, v| [v, k] }
p s.each_pair.to_h
s.each_pair.with_index { |(k, v), i| p [k, v, i] }
s.each_pair { |k, v| p [k, v] }
p s.each_with_index.to_a
p s.each_with_index.next

# its own methods still answer a call that names them
p s.to_h, s.to_a, [*s]

# in a subclass, and one that calls super
class Sub < Struct.new(:a, :b)
  def to_h = {z: 1}
end
p Sub.new(3, 4).each_pair.to_a
M = Struct.new(:a, :b)
class M
  def to_h = super.merge(c: 3)
end
p M.new(5, 6).each_pair.to_a, M.new(5, 6).to_h

# one with a method of the name itself
O = Struct.new(:a) do
  def each_pair = :mine
  def each_with_index = :mine_too
end
p O.new(1).each_pair, O.new(1).each_with_index

# a plain one
p Struct.new(:x).new(7).each_pair.to_a

# members of those names
C = Struct.new(:to_a, :to_h)
p C.new(1, 2).each_with_index.to_a, C.new(1, 2).each_pair.to_a
