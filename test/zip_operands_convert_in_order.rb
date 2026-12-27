# zip evaluates every argument before it converts the first, and copies each converted Array before the next conversion.
$sh = [3, "x"]
$i = [3, 4]
class A1
  def to_ary = $sh
  def each = yield(7)
end
class A2
  def to_ary = ($sh[0] = 9; [5, 6])
  def each = yield(7)
end
class B1
  def to_ary = $i
end
class B2
  def to_ary = ($i[0] = 9; [5, 6])
end
p [0, 1].zip(A1.new, A2.new)
$sh[0] = 3
b = [A1.new, A2.new, 1]
p [0, 1].zip(b[0], b[1])
$sh[0] = 3
p [0, 1].zip(*b[0, 2])
p [0, 1].zip(B1.new, B2.new)
$i[0] = 3
p [0, 1].zip($i, B2.new)
$i[0] = 3
p [0, 1].product(B1.new, B2.new)
class C
  attr_writer :arr
  def initialize = @arr = [1]
  def to_ary = (puts "conv"; @arr)
  def each = yield(7)
  def swap = (puts "arg"; @arr = [9]; [2])
end
c = C.new
p [0].zip(c, c.swap)
class D
  def initialize = @arr = [1]
  def to_ary = (puts "conv"; @arr)
  def swap = (puts "arg"; @arr = [9]; [2])
end
d = D.new
p [0].zip(d, d.swap)
d = D.new
p [0].product(d, d.swap)
def args = (puts "f"; [4, 5])
p [0, 1].zip(D.new, args, { a: 1 }, 7..9, [1, "s"], [], [8].each)
p [[0], 1].zip([D.new, 1][0], args) { |r| p r }
p ["a", "b"].zip(args, D.new, args)
