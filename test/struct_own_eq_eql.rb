# spinel: share
# `eql?` on a Struct or Data class with an `==` of its own compares the members
# by `eql?`, whatever that `==` answers and whatever the operand is held as.

class Any < Struct.new(:x)
  def ==(_o) = true
  def same?(o) = eql?(o)
end
class None < Struct.new(:x)
  def ==(_o) = false
  def same?(o) = eql?(o)
end
class ByEql < Struct.new(:x)
  def ==(o) = eql?(o)
end
class Card < Data.define(:x)
  def ==(_o) = false
  def same?(o) = eql?(o)
end
class CardByEql < Data.define(:x)
  def ==(o) = eql?(o)
end
class AnyBelow < Any
end

p Any.new(1).eql?(Any.new(2)), None.new(1).eql?(None.new(1)), Card.new(x: 1).eql?(Card.new(x: 1))
all = [Any.new(1), Any.new(2), Any.new(1.0), None.new(1), None.new(1.0), Card.new(x: 1), Card.new(x: 1.0), AnyBelow.new(1), 1, nil, "1"]
p all.map { |o| Any.new(1).eql?(o) }, all.map { |o| None.new(1).eql?(o) }, all.map { |o| Card.new(x: 1).eql?(o) }
p all.map { |o| Any.new(1).same?(o) }, all.map { |o| None.new(1).same?(o) }, all.map { |o| Card.new(x: 1).same?(o) }
p all.map { |o| AnyBelow.new(1).same?(o) }, all.map { |o| o.eql?(None.new(1)) }, all.map { |o| o.eql?(Card.new(x: 1)) }

# An `==` that asks `eql?`.
p ByEql.new(1) == ByEql.new(1), ByEql.new(1) == ByEql.new(1.0), ByEql.new(1) != ByEql.new(1), ByEql.new(1) == 1
p [ByEql.new(1), ByEql.new(1.0), ByEql.new(2), 1, nil].map { |o| ByEql.new(1) == o }
p CardByEql.new(x: 1) == CardByEql.new(x: 1), CardByEql.new(x: 1) == CardByEql.new(x: 1.0)
p [CardByEql.new(x: 1), CardByEql.new(x: 1.0), 1, nil].map { |o| CardByEql.new(x: 1) == o }

# As the elements of a container, and as members.
p [None.new(1)].eql?([None.new(1)]), [Any.new(1)].eql?([Any.new(2)]), { a: Card.new(x: 1) }.eql?({ a: Card.new(x: 1) })
p None.new(None.new(1)).eql?(None.new(None.new(1))), None.new(Any.new(1)).eql?(None.new(Any.new(2)))
p [None.new(1), None.new(1), None.new(2)].uniq.size, { None.new(1) => :hit }[None.new(1)]
