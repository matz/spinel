class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = V.new(n + 2)
end
r = (V.new(1)..V.new(7))
p r.include?(V.new(2))
p r.member?(V.new(3))
