# spinel: reject-unsupported: delegated equality condition
# The === form of comparable_eq_below_yielding_eq.rb, on two objects, which
# Kernel#=== asks for being one and the same first, and with a == whose answer
# is the block's.
class Base
  def ==(x) = yield
  def eqq(x) = self === x
end

class Child < Base
  include Comparable
  #: (Child) -> Integer
  def <=>(x) = 0
end

p Child.new.eqq(Child.new)
