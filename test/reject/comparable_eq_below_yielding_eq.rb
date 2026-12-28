# spinel: reject-unsupported: delegated equality condition
# A superclass's == that yields, and below it a class that answers == by
# Comparable's. The run time's compare asks its <=>, whose operand a signature
# types, of an Integer alone, so the superclass's == is kept for `self != x`,
# on an object of either class. It would raise LocalJumpError there, as != gives
# it no block, where CRuby asks the <=>
# (test/comparable_eq_below_superclass_yield.rb).
class Base
  def ==(x) = yield ? true : false
  def ne(x) = self != x
end

class Child < Base
  include Comparable
  #: (Integer) -> Integer
  def <=>(x) = x == 1 ? 0 : 1
end

p Child.new.ne(1)
