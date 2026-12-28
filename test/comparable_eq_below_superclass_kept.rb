# spinel: share
# An == of a class that includes Comparable, or of its superclass, whose operand
# a signature types: the run time's compare asks it of an object of that class
# alone. The superclass's ==, which answers alike in each of these, is not given
# up for it, and is for a <=> that takes a second parameter.
class Value
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(Value) && @n == o.n
  def eq(x) = self == x
  def ne(x) = self != x
end

class Scaled < Value
  include Comparable
  def <=>(o, by = 1) = @n * by <=> o.n * by
end

class Signed < Value
  include Comparable
  #: (Signed) -> Integer
  def <=>(o) = @n - o.n
end

# a <=> with a second parameter below the class that includes Comparable
class Ranked < Value
  include Comparable
  def <=>(o) = @n <=> o.n
end

class RankedBy < Ranked
  def <=>(o, by = 1) = @n * by <=> o.n * by
end

# and where that class has no <=> itself
class Unranked < Value
  include Comparable
end

class UnrankedBy < Unranked
  def <=>(o, by = 1) = @n * by <=> o.n * by
end

class Held
  #: (Ranked, untyped) -> untyped
  def ranked_ne(a, x) = a != x
  #: (Unranked, untyped) -> untyped
  def unranked_ne(a, x) = a != x
end

held = Held.new
[Value.new(1), Value.new(2), Scaled.new(1), Signed.new(1), Signed.new(2), RankedBy.new(2)].each do |x|
  p [Scaled.new(1).eq(x), Scaled.new(1).ne(x), Scaled.new(1) != x, Scaled.new(1) === x]
  p [Signed.new(1).eq(x), Signed.new(1).ne(x)]
  p [held.ranked_ne(Ranked.new(1), x), held.ranked_ne(RankedBy.new(1), x)]
  p held.unranked_ne(UnrankedBy.new(1), x)
end
[Signed.new(1), Signed.new(2)].each do |s|
  p [Signed.new(1) != s, Signed.new(1) === s]
end

# an == whose parameter a signature types, given an object of the class below
class Typed
  attr_reader :n #: Integer
  #: (Integer) -> void
  def initialize(n)
    @n = n
  end
  #: (Typed) -> bool
  def ==(o) = @n == o.n
  #: (Typed) -> bool
  def typed_eq(x) = self == x
end

class TypedSub < Typed
  include Comparable
  def <=>(o) = @n - o.n
end

p Typed.new(1).typed_eq(Typed.new(1))
p Typed.new(1).typed_eq(TypedSub.new(1)), Typed.new(1).typed_eq(TypedSub.new(2))

# no object is of the class with such an ==: there is nothing to keep it for
class Shape
  attr_reader :area #: Integer
  #: (Integer) -> void
  def initialize(area)
    @area = area
  end
  #: (Shape) -> bool
  def ==(o) = false
  #: (Shape) -> bool
  def shape_eq(x) = self == x
  #: (Shape) -> bool
  def shape_ne(x) = self != x
end

class Square < Shape
  include Comparable
  def <=>(o) = @area - o.area
end

p [Square.new(1).shape_eq(Square.new(1)), Square.new(1).shape_ne(Square.new(1))]
p [Square.new(1).shape_eq(Square.new(2)), Square.new(1).shape_ne(Square.new(2))]

# such an == that answers no boolean, which != and === read for its truth
class Named
  attr_reader :name #: String
  #: (String) -> void
  def initialize(name)
    @name = name
  end
  #: (Named) -> String?
  def ==(o) = @name == o.name ? @name : nil
  #: (Named) -> bool
  def named_ne(x) = self != x
  #: (Named) -> bool
  def named_eqq(x) = self === x
end

class Tagged < Named
  include Comparable
  #: (Tagged) -> Integer
  def <=>(o) = name == o.name ? 0 : 1
end

[Named.new("a"), Named.new("b")].each { |o| p [Named.new("a").named_ne(o), Named.new("a").named_eqq(o)] }
[Tagged.new("a"), Tagged.new("b")].each { |o| p [Tagged.new("a").named_ne(o), Tagged.new("a").named_eqq(o)] }

# and one that takes a block, which != and === do not hand it
class Given
  def ==(x) = block_given? ? yield(x) : x == 5
  def given_ne(x) = self != x
  def given_eqq(x) = self === x
end

class GivenBelow < Given
  include Comparable
  #: (Integer) -> Integer
  def <=>(x) = x == 5 ? 0 : 1
end

[5, 2].each { |x| p [GivenBelow.new.given_ne(x), GivenBelow.new.given_eqq(x)] }
