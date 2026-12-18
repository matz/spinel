# spinel: gc-stress
# `super` hands the method it overrides arguments no direct call shows: a
# bare `super` the override's parameters, `super(ys)` its own values. A
# parameter narrowed from the direct callers alone was then handed another
# class's Array (TypeError, refusals, a wrong sum). Each case below has its
# own classes and method name.
class W
  def initialize(n) = @n = n
  def n = @n
end
class Other
  def n = 100
end
# zsuper
class A1
  def via1(xs) = xs.sum { |a| a.n }
end
class B1 < A1
  def via1(xs) = super
end
puts A1.new.via1([W.new(2)])
puts B1.new.via1([Other.new])

# super_args
class A2
  def via2(xs) = xs.sum { |a| a.n }
end
class C2 < A2
  def via2(ys) = super(ys)
end
puts A2.new.via2([W.new(2)])
puts C2.new.via2([Other.new])

# super_built
class A3
  def via3(xs) = xs.sum { |a| a.n }
end
class C3 < A3
  def via3(k) = super([Other.new] * k)
end
puts A3.new.via3([W.new(2)])
puts C3.new.via3(2)

# super_in_block
class A4
  def via4(xs) = xs.sum { |a| a.n }
end
class C4 < A4
  def via4(k)
    t = 0
    k.times { t += super([Other.new]) }
    t
  end
end
puts A4.new.via4([W.new(2)])
puts C4.new.via4(3)

# prepend_super
class A5
  def via5(xs) = xs.sum { |a| a.n }
end
module P5
  def via5(xs) = super([Other.new] + [Other.new])
end
A5.prepend(P5)
puts A5.new.via5([W.new(2)])

# class_method
class A6
  def self.via6(xs) = xs.sum { |a| a.n }
end
class B6 < A6
  def self.via6(xs) = super([Other.new])
end
puts A6.via6([W.new(2)])
puts B6.via6([W.new(5)])

# define_method
class A7
  def via7(xs) = xs.sum { |a| a.n }
end
class B7 < A7
  define_method(:via7) { |xs| super([Other.new]) }
end
puts A7.new.via7([W.new(2)])
puts B7.new.via7([W.new(5)])

# two_params
class A8
  def via8(k, xs) = xs.sum { |a| a.n } * k
end
class B8 < A8
  def via8(k, xs) = super(k, [Other.new])
end
puts A8.new.via8(2, [W.new(2)])
puts B8.new.via8(3, [W.new(5)])

# ivar_from_super
class A9
  def initialize(xs) = @xs = xs
  def total = @xs.sum { |a| a.n }
end
class B9 < A9
  def initialize = super([Other.new])
end
puts A9.new([W.new(2)]).total
puts B9.new.total

# same_class_ok
class A10
  def via10(xs) = xs.sum { |a| a.n }
end
class B10 < A10
  def via10(xs) = super + 1
end
puts A10.new.via10([W.new(2)])
puts B10.new.via10([W.new(3), W.new(4)])

# default_super
class A11
  def via11(xs = [W.new(7)]) = xs.sum { |a| a.n }
end
class B11 < A11
  def via11 = super([Other.new])
end
puts A11.new.via11
puts B11.new.via11

# alias_parent
class A12
  def orig12(xs) = xs.sum { |a| a.n }
  alias_method :via12, :orig12
end
class B12 < A12
  def via12(xs) = super([Other.new])
end
puts A12.new.orig12([W.new(2)])
puts B12.new.via12([W.new(5)])

# defmeth_in_def
class A13
  def via13(xs) = xs.sum { |a| a.n }
end
class B13 < A13
  def self.setup13
    define_method(:via13) { |xs| super([Other.new]) }
  end
end
B13.setup13
puts A13.new.via13([W.new(2)])
puts B13.new.via13([W.new(5)])

# alias_super_body
class A14; def via14(xs) = xs.sum { |a| a.n }; def helper14(xs) = 0; end
class B14 < A14
  def helper14(xs) = super([Other.new])
  alias via14 helper14
end
p A14.new.via14([W.new(1), W.new(2)])
p B14.new.via14([W.new(3)])

# toplevel_reach
def via15(xs) = xs.sum { |a| a.n }
class X015; end
class X115 < X015
  def via15(xs) = super([Other.new])
end
class YB15
  def self.via15(xs) = xs.sum { |a| a.n }
end
class Y15 < YB15
  def via15(xs) = xs.size
  def self.via15(xs) = super([Other.new, Other.new])
end
class Z015
  def via15(xs) = xs.size
end
class Z115 < Z015
  def via15(xs) = super([Other.new]) + 10
end
puts via15([W.new(5)])
puts X115.new.via15([W.new(6)])
puts Y15.via15([W.new(7)])
puts YB15.via15([W.new(7)])
puts Y15.new.via15([W.new(8)])
puts Z115.new.via15([W.new(9)])

# init_explicit
class Base16
  def initialize(xs = []) = @base = xs
  def base_total = @base.sum { |a| a.n }
end
class Keep16 < Base16
  def initialize(xs)
    super()
    @xs = xs
  end
  def total = @xs.sum { |a| a.n }
end
class Named16 < Base16
  def initialize(name, xs)
    super([W.new(name.size)])
    @xs = xs
  end
  def total = @xs.sum { |a| a.n }
end
class Passes16 < Base16
  def initialize(ys) = super(ys)
end
class Mapped16 < Base16
  def initialize(ys) = super(ys.map { |y| y })
end
puts Keep16.new([W.new(2)]).total
puts Named16.new("abc", [W.new(4)]).total
puts Named16.new("abc", [W.new(4)]).base_total
puts Base16.new([W.new(5)]).base_total
puts Passes16.new([Other.new]).base_total
puts Mapped16.new([Other.new, Other.new]).base_total

# init_assign
class B17
  def initialize(ys) = (ys << Other.new; @ys = ys)
  def bs = @ys.size
end
class C17 < B17
  def initialize(xs)
    super(ys = xs)
    @t = xs.sum { |a| a.n }
  end
  def t = @t
end
puts C17.new([W.new(1)]).t
puts B17.new([W.new(9)]).bs

# selfnew_sub
class C18
  def self.new(xs) = super(xs.map { |x| x.n == 1 ? Other.new : x })
  def initialize(xs); @xs = xs; end
  def cls = @xs.map { |a| a.class.name }
end
class D18 < C18
  def initialize(xs); @dx = xs; xs << Other.new if xs.size == 3; end
  def cls = @dx.map { |a| a.class.name }
end
p D18.new([W.new(2)]).cls
p D18.new([W.new(1)]).cls

# selfnew_removed
class P19
  def initialize(xs); @names = xs.map { |a| a.class.name }; end
  def names = @names
end
class A19 < P19
  def self.new(xs) = super(xs + [Other.new])
  def initialize(xs); @names = ["A19"]; end
  remove_method :initialize
end
p A19.new([W.new(1)]).names
p P19.new([W.new(1)]).names
p P19.new([W.new(1), W.new(1)]).names

# selfnew_dsm_string
class C20
  define_singleton_method("new") { |xs| super(xs.map { |x| x.n == 1 ? Other.new : x }) }
  def initialize(xs); @xs = xs; end
end
class D20 < C20
  def initialize(xs); @dx = xs; xs << W.new(9) if xs.size == 3; end
  def cls = @dx.map { |a| a.class.name }
end
p D20.new([W.new(2)]).cls
p D20.new([W.new(1)]).cls

# selfnew_late_init
class P21
  def initialize(xs); @names = xs.map { |a| a.class.name }; end
  def names = @names
end
class A21 < P21
  def self.new(xs) = super(xs + [Other.new])
end
first = A21.new([W.new(1)]).names
class A21
  def initialize(xs); @names = ["A21"]; end
end
p first
p A21.new([W.new(1)]).names
p P21.new([W.new(1)]).names
