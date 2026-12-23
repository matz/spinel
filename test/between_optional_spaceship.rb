# Comparable#between? and clamp on a class whose <=> takes an optional parameter
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o, k = 0) = (n + k) <=> o.n
  def inspect = "V#{n}"
end

p V.new(1) < V.new(2)
p V.new(2).between?(V.new(1), V.new(3))
p V.new(5).between?(V.new(1), V.new(3))
p V.new(0).between?(V.new(1), V.new(3))
p V.new(5).clamp(V.new(1), V.new(3))
p V.new(2).clamp(V.new(1), V.new(3))
p [V.new(3), V.new(1), V.new(2)].sort
