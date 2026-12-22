class V
  attr_reader :n
  def initialize(n) = @n = n
  def +(o) = V.new(@n + o)
  def -(o) = V.new(@n - o)
  def *(o) = V.new(@n * o)
end

class Box
  attr_accessor :v
end

b = Box.new
b.v = V.new(1)
b.v += 1
p b.v.n
b.v -= 5
p b.v.n
b.v *= 3
p b.v.n
r = (b.v += 10)
p r.n, b.v.n

boxes = [Box.new, Box.new]
boxes.each { |x| x.v = V.new(4) }
boxes[1].v += 1
p boxes[0].v.n, boxes[1].v.n

def bump(box)
  box.v += 100
  nil
end
bump(b)
p b.v.n

Pair = Struct.new(:left, :right)
pr = Pair.new(V.new(1), V.new(2))
pr.left += 5
pr.right -= 5
p pr.left.n, pr.right.n

class Counter
  attr_accessor :total
  def initialize = @total = 0
end
c = Counter.new
c.total += 3
c.total *= 4
p c.total
