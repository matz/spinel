# spinel: share
# A <=> that answers an object, of a class nothing else here builds and with a
# > and a < nothing here calls: Comparable's == asks it both, also where the
# superclass that writes self == x has a == of its own.
class Base
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = true
  def check(o) = self == o
end

class Sign
  def initialize(by) = @by = by
  def >(o) = @by > o
  def <(o) = @by < o
end

class Child < Base
  include Comparable
  def <=>(o) = Sign.new(n - o.n)
end

p Child.new(1).check(Child.new(1)), Child.new(2).check(Child.new(1)), Child.new(1).check(Child.new(2))
