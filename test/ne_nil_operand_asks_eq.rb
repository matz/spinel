# spinel: share
# Where the program compares a class's objects with each other and with nil
# alone, `a != nil` asks their `==` as `a != b` does: one defined again later,
# one that never returns, one that answers nil, and so does a collection's
# search for nil. (Each class here has to be kept from any other operand: one
# would have its `==` take every kind.)
class Later
  def ==(o) = false
end
def later(a, b) = [a == b, a != nil]
one = Later.new
p later(one, Later.new)
class Later
  def ==(o) = true
end
p later(one, Later.new)

class Shape
  def ==(o) = raise(NotImplementedError, "no == yet")
end
def try
  yield
rescue NotImplementedError, NoMethodError => e
  e.message
end
shape = Shape.new
p try { shape == Shape.new }, try { shape != nil }, try { shape == nil }, try { shape != Shape.new }
maybe_shape = ARGV.length > 0 ? nil : shape
p try { maybe_shape != nil }, try { maybe_shape == nil }

class Blank
  def ==(o) = nil
end
blank = Blank.new
p [blank == Blank.new, blank != nil, blank != blank]

class Point
  attr_reader :x
  def initialize(x) = @x = x
  def ==(o) = o ? x == o.x : (puts "nil asked"; true)
  def differs(o) = self != o
end
point = Point.new(1)
p [point == Point.new(1), point != Point.new(2), point != nil, point.differs(nil), point.differs(Point.new(1))]
p [[point].include?(nil), [point, nil].index(nil), [point] == [nil], [point] != [Point.new(1)]]

class Strict
  attr_reader :x
  def initialize(x) = @x = x
  def ==(o) = x == o.x
end
strict = Strict.new(1)
p try { strict == Strict.new(1) }, try { strict != nil }, try { [strict].include?(nil) }, try { [strict, nil].index(nil) }

class Sized
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = o ? n <=> o.n : (puts "<=> asked"; 0)
end
sized = Sized.new(1)
p [sized != Sized.new(1), sized != Sized.new(2), sized != nil, sized == nil, [sized].include?(nil)]
class Flip < Sized
  def ==(o) = !super
end
flip = Flip.new(1)
p [flip == Flip.new(1), flip != Flip.new(2), flip != nil, [flip].include?(nil), [flip].include?(Flip.new(2))]

class CmpBase
  def ==(o) = true
  def differs(o) = self != o
end
class CmpZeroChild < CmpBase
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = o ? n <=> o.n : 0
end
class CmpSingChild < CmpBase
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = o ? n <=> o.n : 0
end
class CmpStrictChild < CmpBase
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end
cmp_base = CmpBase.new
cmp_zero = CmpZeroChild.new(1)
p cmp_zero <=> cmp_zero
p [cmp_zero.differs(nil), cmp_zero.differs(cmp_zero)]
p [cmp_base, cmp_zero].map { |x| x.differs(nil) }
cmp_sing_a = CmpSingChild.new(1)
cmp_sing_b = CmpSingChild.new(1)
def cmp_sing_b.tag = :s
p cmp_sing_a <=> cmp_sing_a
p [cmp_sing_a.differs(nil), cmp_sing_a.differs(cmp_sing_b), cmp_sing_b.differs(nil)]
cmp_strict = CmpStrictChild.new(1)
p [cmp_strict <=> cmp_strict, try { cmp_strict <=> nil }, try { cmp_strict.differs(nil) }, try { cmp_strict.differs(cmp_strict) }]
