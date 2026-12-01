# Operator calls nested 14 deep on values of several classes (Integer,
# Float, Rational and two classes of the program's own, each with +, - and
# *): each level used to render the level below it about 3.5 times over, as
# a declined operand ordering was attempted again inside every attempt of
# its parent, so this took hours to compile (#13249); ruby/matrix is full of
# such expressions.
class A
  def initialize(v) = @v = v
  def +(o) = A.new(1)
  def -(o) = A.new(2)
  def *(o) = A.new(3)
  def coerce(x) = [self, x]
end
class B
  def initialize(v) = @v = v
  def +(o) = B.new(1)
  def -(o) = B.new(2)
  def *(o) = B.new(3)
  def coerce(x) = [self, x]
end
def pick(i) = [1, 2.5, Rational(1, 3), A.new(1), B.new(2)][i % 5]
[0, 1, 2, 3, 4].each do |k|
  x = pick(k)
  p((((((((((((((((x * pick(0) + x - pick(1)) * pick(1) + x - pick(2)) * pick(2) + x - pick(3)) * pick(3) + x - pick(4)) * pick(4) + x - pick(5)) * pick(5) + x - pick(6)) * pick(6) + x - pick(7)) * pick(7) + x - pick(8)) * pick(8) + x - pick(9)) * pick(9) + x - pick(10)) * pick(10) + x - pick(11)) * pick(11) + x - pick(12)) * pick(12) + x - pick(13)) * pick(13) + x - pick(14))).class)
end
