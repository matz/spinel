# A Struct class that includes Comparable answers == by its <=>:
# Comparable#== is ahead of Struct#== among its ancestors. eql? stays
# Struct's, which Comparable has none of.
S = Struct.new(:a, :b) do
  include Comparable
  def <=>(o) = a <=> o.a
end
p S.new(1, 2) == S.new(1, 3)
p S.new(1, 2) != S.new(1, 3)
p S.new(1, 2) == S.new(2, 2)
p S.new(1, 2).eql?(S.new(1, 3))
p S.new(1, 2) < S.new(2, 0)

T = Struct.new(:a)
class T
  include Comparable
  def <=>(o) = 0
end
p T.new(1) == T.new(2)

class P < Struct.new(:a)
  include Comparable
  def <=>(o) = a.abs <=> o.a.abs
end
p P.new(-3) == P.new(3)
p [P.new(-3), P.new(1)].include?(P.new(3))

Q = Struct.new(:a)
p Q.new(1) == Q.new(1)
p Q.new(1) == Q.new(2)
x = ARGV.empty? ? S.new(1, 2) : 1
p x == S.new(1, 3)
p [S.new(1, 2)] == [S.new(1, 3)]
p({k: S.new(1, 2)} == {k: S.new(1, 3)})
case S.new(1, 2)
when S.new(1, 9) then p :hit
else p :miss
end
