# Struct's own to_a is in front of the one the program adds to Enumerable,
# so the program's Enumerable methods are not given to a Struct class.
# (CRuby prints [3, 4] and [6, 8].)
module Enumerable
  def to_a = :enum_to_a
  def dbl = map { |x| x * 2 }
end
P = Struct.new(:x, :y)
pt = P.new(3, 4)
p pt.to_a
p pt.dbl
