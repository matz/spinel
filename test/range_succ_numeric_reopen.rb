# a Range of a Numeric subclass steps by a succ reopened on Numeric, whose self is boxed
class Numeric
  def succ(d = 1) = self.class.new(n + d)
end
class V < Numeric
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end
p V.new(1).succ.n
p (V.new(1)..V.new(3)).map(&:n)
