# Array#== hands itself to an operand with a public to_ary, a def or a reader, and to no other.
class A
  def to_ary = [1]
  def ==(o) = true
end
class P
  def to_ary = [1]
  private :to_ary
  def ==(o) = true
end
class Q < A
  protected :to_ary
end
class R
  attr_reader :to_ary
  def ==(o) = true
end
class W
  attr_reader :to_ary
  private :to_ary
  def ==(o) = true
end
class N
  def ==(o) = true
end
S = Struct.new(:to_ary) do
  def ==(o) = true
end
class U < A
  undef_method :to_ary
end
class Z
  def to_ary(x) = [x]
  def ==(o) = true
end
x = [A.new, P.new, Q.new, R.new, W.new, N.new, S.new(1), U.new, Z.new, 1, nil]
x.each { |e| p [1] == e }
p [[1], 3] == [x[0], 3], [[1], 3] == [x[1], 3], [3, [1]].include?(x[1]), [3, [1]].count(x[0])
