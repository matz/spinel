# A boxed value (an element of a mixed Array, a parameter called with
# several kinds) reaches a method the program adds to a builtin module or
# class its class has among its ancestors: Comparable, Numeric, Kernel,
# Object, Enumerable. A method of the value's own class, of the program's
# or the builtin's, answers first, as in CRuby.
module Comparable
  def ctag = "cmp"
  def within?(lo, hi) = self >= lo && self <= hi
  def zero? = "cmp zero?"
  def kind = "cmp"
  def twice = [kind, self.kind]
end
class String
  def kind = "str"
end
class Numeric
  def ntag = "num"
  def kind = "num"
end
module Kernel
  def ktag = "ker"
end
class Object
  def otag = "obj"
end
module Enumerable
  def etag = "enum"
end
class Box
  include Comparable
  attr_reader :v
  def initialize(v) = (@v = v)
  def <=>(o) = v <=> o.v
end

[1, "a", 2.5, :s, Rational(1, 3), 2**70, Time.at(0)].each { |x| p x.ctag }
[1, 2.5, Rational(1, 3), 2**70, Complex(1, 2)].each { |x| p x.ntag }
[1, "a", nil, :s, [1], {a: 1}, 1..2, Rational(1, 2)].each { |x| p [x.ktag, x.otag] }
[[1], {a: 1}, (1..2)].each { |x| p x.etag }
vals = [1, "m", 2.5, :s, Rational(1, 2), Box.new(3), 2**70]
vals.each { |x| p [x.kind, x.twice] }
[0, "a", 0.0].each { |x| p x.zero? }
p [5, "m", 2.5].map { |x| x.is_a?(String) ? x.within?("a", "z") : x.within?(1, 10) }
p vals[5].within?(Box.new(1), Box.new(4))
def pick(v) = v.kind
p pick(1), pick("s"), pick(:t)
