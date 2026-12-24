# A splat of a value the compiler holds boxed: a Float Range raises as its
# to_a does, a Range of objects splats its members.
r = 1.0..3.0
r = [1, r].last
begin
  p [*r]
rescue => e
  puts e.class, e.message
end
q = [1, 1..3].last
p [*q]
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = V.new(n + 1)
  def inspect = "V#{n}"
end
o = [1, V.new(1)..V.new(3)].last
p [*o]
