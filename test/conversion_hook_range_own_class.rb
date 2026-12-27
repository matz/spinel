# A class of a module's own named Range, with no alias of the builtin
# Range, defines its own to_a: a splat of a Range still converts by
# Range#to_a.
class Range; end
module M
  class Range
    def to_a = [:own]
  end
end
def f(v) = [*v]
p f(1..3)
p M::Range.new.to_a
module N
  R = M::Range
  class R
    def to_a = [:n]
  end
end
p f(1..2)
p M::Range.new.to_a
# `R = Range` in a module that has its own Range reads that class
module P
  class Range; end
  R = Range
  class R
    def to_a = [:p]
  end
end
p f([1, 1..3].last)
p P::R.new.to_a
# a constant written in `class << self` is the singleton class's
module S
  class << self
    R = Range
  end
end
class S::R
  def to_a = [:s]
end
p f([1, 1..3].last)
p S::R.new.to_a
# a relative path in an alias's value is read from the alias's namespace
module N; X = ::Range; end
module Q
  module N; class X; end; end
  R = N::X
end
class Q::R
  def to_a = [:q]
end
p f([1, 1..3].last)
p Q::R.new.to_a
