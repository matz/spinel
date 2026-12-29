# x += v on a variable that may hold an object: each write runs the operator that stands when it runs.
class V
  attr_reader :n
  def initialize(n) = @n = n
end
def add(x)
  x += 1
  x.is_a?(V) ? x.n : x
end
p add(5)
p((add(V.new(1)) rescue $!.class))
class V
  def +(o) = V.new(@n + o)
end
p add(V.new(1))
class V
  undef +
end
p((add(V.new(1)) rescue $!.class))
class V
  attr_reader :n
  def initialize(n) = @n = n
  def -(o) = V.new(@n - o)
end
class Box
  def initialize(v) = @v = v
  def down
    @v -= 1
    @v.is_a?(V) ? @v.n : @v
  end
end
p Box.new(V.new(9)).down, Box.new(9).down
class V
  def -(o) = V.new(@n - o * 5)
end
p Box.new(V.new(9)).down, Box.new(9).down
class W < V
end
p Box.new(W.new(9)).down
class W
  def -(o) = "w#{o}"
end
p((Box.new(W.new(9)).down rescue $!.class))
class V
  attr_reader :n
  def initialize(n) = @n = n
  def +(o) = V.new(@n + o)
end
x = [V.new(0), 3][0]
2.times do |i|
  x += 1
  p x.n
  class V
    def +(o) = V.new(@n + o * 10)
  end
end
y = [V.new(0), 3][0]
y += y.n + 1
p y.n
