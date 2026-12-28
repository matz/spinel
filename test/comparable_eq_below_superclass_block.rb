# spinel: share
# A superclass with no == of its own asks self.==(o) with a block, which the ==
# of one class below takes. The run time's compare hands a method no block, so
# it is not made to call that one, which would raise LocalJumpError; the class
# beside it that is Comparable is asked its <=>, here one that asks an == too.
class Value
  attr_reader :n
  def initialize(n) = @n = n
  def eq_by(o) = self.==(o) { |v| v > 5 }
end

class Taking < Value
  def ==(o) = yield(o)
end

class Compared < Value
  include Comparable
  def <=>(o) = o == @n ? 0 : 1
end

p Taking.new(1).eq_by(2)
p Compared.new(1).eq_by(1), Compared.new(1).eq_by(2)
