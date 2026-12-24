# spinel: int64
# A method the program adds to Comparable is behind the ones Integer, Float
# and Numeric have of their own: only a name none of them has reaches it.
module Comparable
  def >(o) = :cmp_gt
  def <(o) = :cmp_lt
  def >=(o) = :cmp_ge
  def <=(o) = :cmp_le
  def ==(o) = :cmp_eq
  def positive? = :cmp_positive
  def zero? = :cmp_zero
  def succ = :cmp_succ
  def abs = :cmp_abs
  def clamp(a, b) = :cmp_clamp
  def between?(a, b) = :cmp_between
  def extra(o) = [:cmp_extra, self > o]
end

p 0 > 5, 5 < 0, 0 >= 5, 5 <= 0, 0 == 5
p 1.0 > 2.0, 2.0 < 1.0, 1.0 >= 2.0, 2.0 <= 1.0, 1.0 == 2.0
p 2**70 > 2**71, 2**71 < 2**70, 2**70 == 2**71
p 0 > 5.0, 0.0 > 5
p 0.positive?, 1.zero?, 1.succ, -1.abs
p 0.0.positive?, 1.0.zero?, -1.5.abs

# Comparable's own names, and a new one, are taken from the reopening
p 5.clamp(1, 2), 5.between?(1, 2), 5.0.clamp(1, 2), 5.0.between?(1, 2)
p 0.extra(5), 0.0.extra(5)

class Box
  def initialize(n) = @n = n
  def over?(o) = @n > o
end
p Box.new(0).over?(5), Box.new(0.0).over?(5)
p 0.send(:>, 5), 0.public_send(:<, -5)
n = 0
n += 1 while n < 3
p n
p [3, 1, 2].select { |x| x > 1 }, [3, 1, 2].max

# a String has no `>` of its own: Comparable's is the one it has
p "a" > "b", "a" == "b"
v = [0, "a"][ARGV.size]
p v > 5
