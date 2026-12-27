# A class-body macro runs past a call that may run a stored block with a
# `private def` in it (`R#r` splats an Enumerator): the block defines
# nothing of the macro's name. An attr_reader named `each` reaches the
# stored code from N.mk's calls too.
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
