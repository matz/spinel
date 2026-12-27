# Several objects with to_ary given to a set operation, and one added to an Array by an operator assignment.
class R
  def initialize(v) = @v = v
  def to_ary = (puts "to_ary #{@v.inspect}"; @v)
end
class T
  def initialize(v) = @v = v
  def to_ary = [@v]
end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
def arg(x) = (puts "arg"; x)
e { [0].union(arg(R.new([1])), arg(R.new(["q"]))) }
e { [0, 1, 2].difference(R.new([1]), [2]) }
e { [0, 1, 2].intersection([2, 1], T.new(1)) }
e { [0].union(T.new(1), T.new(2)) }
e { ["a"].union(T.new("b"), ["c"], R.new([nil])) }
e { [0].union(R.new([1]), R.new(5)) }
e { [0].difference(T.new(1), 5) }
x = [1]
x += T.new(3)
x |= T.new(3)
p x
x -= T.new(1)
p x
y = [1, "z"]
y += R.new([:s])
y &= R.new([:s, 1])
p y
class H
  attr_reader :a
  @@c = [1]
  def initialize = @a = [1]
  def go(o) = @a += o
  def cv(o) = (@@c += o; @@c)
end
h = H.new
h.go(R.new([2]))
p h.a, h.cv(T.new(5))
$g = ["s"]
$g += R.new(["t"])
p $g
e { z = [1]; z += R.new(5); z }
class N
  attr_reader :v
  def initialize(v) = @v = v
  def +(o) = N.new(@v + o.to_ary.size)
end
n = N.new(1)
n += T.new(1)
p n.v
w = 0
[1, 2].each { |i| x += T.new(i); w += i }
p x, w
