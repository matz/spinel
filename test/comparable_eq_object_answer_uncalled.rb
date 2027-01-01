# spinel: share
# A <=> that answers an object, of a class nothing else here builds and with a
# > and a < nothing here calls: Comparable's == asks it both.
class Sign
  def initialize(by) = @by = by
  def >(o) = @by > o
  def <(o) = @by < o
end

class Child
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = Sign.new(n - o.n)
end

p Child.new(1) == Child.new(1), Child.new(2) == Child.new(1), Child.new(1) == Child.new(2)
