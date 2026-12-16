# A class-body macro is not run where a stored block that defines a method
# may run before it: `R#r` splats an Enumerator, whose block has a
# `private def`. The asks of N.mk, whose own `private def` is a body the
# compiler follows, answer for less than that one needs, and what they
# found may not be kept for it (an attr_reader named `each` reaches the
# stored code from them).
X = []
E = []
module Macros
  def attribute(name)
    define_method(name) { "x" }
    0
  end
end
E << Enumerator.new { |y|
  private def zz = 1
  y << 1
}
class Bag
  attr_reader :each
end
module Q
  def self.two(n)
    [n].each { |x| yield x }
    0
  end
  def self.q(n)
    X[0].call(n) if n > 5
    0
  end
end
module R
  def r(n)
    a = [*E[0]]
    0
  end
end
class N
  extend R
  def self.mk(n)
    private def helper(n) = 0
    r(n) if n > 5
    Q.q(n)
    0
  end
  mk(1)
end
class P1
  extend Macros
  extend R
  r(1)
  attribute :t1
end
p P1.instance_methods(false)
