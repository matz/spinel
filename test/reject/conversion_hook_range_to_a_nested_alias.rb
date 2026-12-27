# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `Range = ::Range` in a module, then `class Range` in that module (or a
# chain of aliases, `A = Range; B = A; class B`) reopens Range itself: the
# conversion below is refused.
# A class of the module's own named Range (no alias) is not Range: see
# test/conversion_hook_range_own_class.rb.
module M
  Range = ::Range
  class Range
    def to_a = [:redefined]
  end
end
def f(v) = [*v]
p f(1..3)
