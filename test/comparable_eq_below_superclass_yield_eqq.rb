# spinel: share
# A superclass's == that yields, in a program whose one compare is a ===: the
# run time's compare asks that == of an object of the superclass all the same,
# and the <=> of one of the class below, which is Comparable.
class Base
  def ==(x) = yield
  def eqq(x) = self === x
end

class Child < Base
  include Comparable
  def <=>(x) = 1
end

p Child.new.eqq(1)
begin
  p Base.new.eqq(1)
rescue LocalJumpError => e
  p e.message
end
