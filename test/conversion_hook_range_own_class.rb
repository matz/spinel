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
