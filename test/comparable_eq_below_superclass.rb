# spinel: share
# `self == x`, `self != x` and `self === x` in a superclass, on an object of a
# class below it that includes Comparable: Comparable's == comes ahead of the
# superclass's (or BasicObject's), and asks the <=> of the object's class.
class Base
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = true
  def eq(x) = self == x
  def ne(x) = self != x
  def case_eq(x) = self === x
end

module Never
  def ==(o) = false
end

class Sub < Base
  include Comparable
  def <=>(o) = o.is_a?(Base) ? @n % 10 <=> o.n % 10 : nil
end

# what comes ahead of Comparable's: the class's own ==, before or after the
# include, and a module's included after it; its own != for != alone
class Own < Base
  include Comparable
  def ==(o) = o.is_a?(Symbol)
  def <=>(o) = 0
end

class Before < Base
  def ==(o) = o.is_a?(Symbol)
  include Comparable
  def <=>(o) = 0
end

class After < Base
  include Comparable
  include Never
  def <=>(o) = 0
end

class Ne < Base
  include Comparable
  def !=(o) = :own_ne
  def <=>(o) = 1
end

# no <=> to ask: only the object itself is equal
class None < Base
  include Comparable
end

# below the class that includes it
class Deep < Sub
  def <=>(o) = o.is_a?(Base) ? @n % 100 <=> o.n % 100 : nil
end

class DeepEq < Sub
  def ==(o) = o.is_a?(Symbol)
end

class Plain < Base
end

def row(a, x) = [a.eq(x), a.ne(x), a.case_eq(x)]

mixed = [Sub.new(11), Sub.new(2), Base.new(1), :sym, 1, nil]
[Base, Sub, Own, Before, After, Ne, None, Deep, DeepEq, Plain].each do |k|
  a = k.new(1)
  p [k, *mixed.map { |x| row(a, x) }]
  p [k, row(a, a)]
end

# the class known, the operand boxed
p mixed.map { |x| Sub.new(1) == x }
p mixed.map { |x| Sub.new(1) != x }
p mixed.map { |x| Own.new(1) != x }
p mixed.map { |x| After.new(1) != x }
p mixed.map { |x| Ne.new(1) != x }
p mixed.map { |x| Deep.new(1) != x }

# held as the superclass, by a signature
class Held
  #: (Base, Base) -> untyped
  def held_eq(a, b) = a == b
  #: (Base, Base) -> untyped
  def held_ne(a, b) = a != b
  #: (Base, untyped) -> untyped
  def held_ne_any(a, x) = a != x
end

held = Held.new
base = Base.new(1)
one = Sub.new(1)
eleven = Sub.new(11)
two = Sub.new(2)
p [held.held_eq(base, two), held.held_ne(base, two)]
p [held.held_eq(one, eleven), held.held_ne(one, eleven)]
p [held.held_eq(one, two), held.held_ne(one, two)]
p mixed.map { |x| [held.held_ne_any(base, x), held.held_ne_any(one, x)] }

# of a class told at run time
def pick(i) = i == 0 ? Base.new(1) : Sub.new(i)
3.times do |i|
  a = pick(i)
  p [a.class, a == Sub.new(11), a != Sub.new(11), a == Sub.new(3), a != Sub.new(3)]
end

# no == in the superclass, and every operand of one class. (The names are not
# those `row` calls: its receiver may be any object, so what it passes would be
# an operand of these methods too)
class Bare
  attr_reader :n
  def initialize(n) = @n = n
  def bare_eq(x) = self == x
  def bare_ne(x) = self != x
  def bare_case(x) = self === x
end

class BareSub < Bare
  include Comparable
  def <=>(o) = @n % 10 <=> o.n % 10
end

sub = BareSub.new(1)
same = BareSub.new(11)
other = BareSub.new(2)
p [sub.bare_eq(same), sub.bare_ne(same), sub.bare_case(same)]
p [sub.bare_eq(other), sub.bare_ne(other), sub.bare_case(other)]
p [sub.bare_eq(sub), sub.bare_ne(sub), sub.bare_case(sub)]
p [Bare.new(1).bare_eq(sub), Bare.new(1).bare_ne(sub), Bare.new(1).bare_case(sub)]

# Comparable in the superclass itself, and the <=> only below it
class Abstract
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def abs_eq(x) = self == x
  def abs_ne(x) = self != x
  def abs_case(x) = self === x
end

class Concrete < Abstract
  def <=>(o) = @n % 10 <=> o.n % 10
end

below = Concrete.new(1)
equal = Concrete.new(11)
apart = Concrete.new(2)
p [below.abs_eq(equal), below.abs_ne(equal), below.abs_case(equal)]
p [below.abs_eq(apart), below.abs_ne(apart), below.abs_case(apart)]
p [below.abs_eq(below), below.abs_ne(below), below.abs_case(below)]
p [Abstract.new(1).abs_eq(below), Abstract.new(1).abs_ne(below), Abstract.new(1).abs_case(below)]

# a superclass's == that answers no boolean: the class below answers one
class Named
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = :named
  def eq(x) = self == x
  def ne(x) = self != x
  def if_ne(x) = self != x ? :ne : :eq
end

class NamedSub < Named
  include Comparable
  def <=>(o) = @n <=> o.n
end

[Named.new(1), NamedSub.new(1)].each do |o|
  p [o.eq(NamedSub.new(1)), o.ne(NamedSub.new(1)), o.if_ne(NamedSub.new(1))]
  p [o.eq(NamedSub.new(2)), o.ne(NamedSub.new(2)), o.if_ne(NamedSub.new(2))]
end

# self as the operand: the superclass's == is given an object of the class
# below, and that class's <=> one of the superclass
class Flip
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = @n == o.n
  def flip_eq(x) = self == x
  def flip(x) = x.flip_eq(self)
  def flip_first(list) = list[0] == self
end

class FlipSub < Flip
  include Comparable
  def <=>(o) = @n - o.n - 1
end

p Flip.new(1) == Flip.new(1)
p FlipSub.new(1).flip(Flip.new(1)), Flip.new(1).flip(FlipSub.new(1)), Flip.new(1).flip(FlipSub.new(2))
[Flip.new(1), FlipSub.new(1), FlipSub.new(2)].each do |o|
  p [Flip.new(1).flip_first([o, "s"]), FlipSub.new(1).flip_first([o, "s"])]
end

# a <=> that answers nil, or raises; neither is asked about the object itself
class NilCmp < Base
  include Comparable
  def <=>(o)
    puts "asked"
    nil
  end
end

class RaiseCmp < Base
  include Comparable
  def <=>(o) = raise(ArgumentError, "compared with #{o.inspect}")
end

def try
  yield
rescue ArgumentError => e
  e.message
end

[NilCmp, RaiseCmp].each do |k|
  a = k.new(1)
  p row(a, a)
  p try { a.eq(3) }
  p try { a.ne(3) }
  p try { a.case_eq("s") }
end

# a superclass's == that only raises, and so has no answer of its own
class Raising
  def ==(o) = raise(NotImplementedError, "no ==")
  def same(o) = self == o
  def other(o) = self != o
  def like(o) = self === o
end

class RaisingSub < Raising
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n <=> o.n
end

[RaisingSub.new(1), RaisingSub.new(2)].each do |o|
  p [RaisingSub.new(1).same(o), RaisingSub.new(1).other(o), RaisingSub.new(1).like(o)]
end
