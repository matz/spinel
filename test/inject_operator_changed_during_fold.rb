# A fold reads the operator a variable holds once, though a step changes it.
class W
  attr_reader :v
  def initialize(v) = @v = v
  def add(o)
    $op = :sub
    W.new(@v + o.v)
  end
  def sub(o) = W.new(@v - o.v)
end
$op = :add
p [W.new(1), W.new(2), W.new(3)].inject($op).v
$op = :add
p [1, 2, 3].map { |i| W.new(i) }.reduce(W.new(10), $op).v
class Q
  def go
    @op = "gcd"
    [(4..6).inject(@op), (12..13).reduce(100, @op)]
  end
end
p Q.new.go
