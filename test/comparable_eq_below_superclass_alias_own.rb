# spinel: share
# As comparable_eq_below_superclass_alias.rb, where the superclass has a == of
# its own: the aliases of == run that one, on an object of the class below
# too, whose own == is Comparable's.
class Base
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(Base) && n == o.n
  alias eql? ==
  alias_method :same?, :==
  alias differs? !=
  def hash = n
  def eq(o) = self == o
end

class Sub < Base
  include Comparable
  def <=>(o) = n % 10 <=> o.n % 10
end

a = Sub.new(1)
b = Sub.new(11)
c = Sub.new(1)
p a.eql?(b), a.same?(b), a.differs?(b), a == b, a.eq(b)
p a.eql?(c), a.same?(c), a.differs?(c), a == c, a.eq(c)
p Base.new(1).eql?(Base.new(1)), Base.new(1).same?(Base.new(11)), Base.new(1).eq(Base.new(11))
p({ a => 1 }.key?(c), { a => 1 }.key?(b), [a, b, c].uniq.size)
