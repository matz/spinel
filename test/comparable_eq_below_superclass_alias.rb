# spinel: share
# An alias of == is the method its class had where the alias stands. Without
# Comparable that is BasicObject's, identity, also on an object of a class
# below that includes Comparable; an alias of != asks the object's own ==.
class Base
  attr_reader :n
  def initialize(n) = @n = n
  alias same? ==
  alias_method :identical?, :==
  alias === ==
  alias differs? !=
  def eq(o) = self == o
  def same_as(o) = same?(o)
end

class Sub < Base
  include Comparable
  def <=>(o) = n % 10 <=> o.n % 10
end

a = Sub.new(1)
b = Sub.new(11)
c = Sub.new(2)
p a.same?(b), a.identical?(b), a === b, a.same_as(b), a.same?(a), a.identical?(a), a === a
p a == b, a.eq(b), a.differs?(b), a == c, a.eq(c), a.differs?(c), a.differs?(a)

# With Comparable ahead of the alias, it is Comparable's, by the <=> below.
class Ordered
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  alias equals? ==
end

class Ranked < Ordered
  def <=>(o) = n % 10 <=> o.n % 10
end

p Ranked.new(1).equals?(Ranked.new(11)), Ranked.new(1).equals?(Ranked.new(2))

# ...and after it, not.
class Late
  attr_reader :n
  def initialize(n) = @n = n
  alias one? ==
  include Comparable
end

class Later < Late
  def <=>(o) = n % 10 <=> o.n % 10
end

d = Later.new(1)
p d.one?(Later.new(11)), d.one?(d), d == Later.new(11)
