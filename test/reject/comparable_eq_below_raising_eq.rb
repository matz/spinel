# spinel: reject-unsupported: delegated equality condition
# As comparable_eq_below_yielding_eq.rb, with a superclass's == that only
# raises. The one answer the call could have is the boolean of Comparable's,
# which the kept == does not run.
class Base
  def ==(x) = raise(NotImplementedError, "no ==")
  def ne(x) = self != x
end

class Child < Base
  include Comparable
  #: (Child) -> Integer
  def <=>(x) = 0
end

p Child.new.ne(Child.new)
