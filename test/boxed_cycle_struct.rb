# A blockless cycle on a boxed Struct goes over its members, and its size is made of theirs.
def b(x) = [x, 1][0]
Pair = Struct.new(:a, :b)
x = b(Pair.new(1, "two"))
p x.cycle.first(3), x.cycle(2).to_a, x.cycle(0).to_a
p x.cycle.size, x.cycle(3).size, x.cycle(0).size
p x.cycle(2).each_slice(3).to_a, x.cycle(2).each_slice(3).size
e = x.cycle
p e.next, e.next, e.next
p x.cycle(2)

class Sized < Struct.new(:a, :b)
  def size = 7
end
class Walked < Struct.new(:a, :b)
  def each; yield 9; end
end
p b(Sized.new(1, 2)).cycle(2).size, b(Sized.new(1, 2)).cycle(2).to_a
p b(Walked.new(1, 2)).cycle(2).size, b(Walked.new(1, 2)).cycle(2).to_a

Point = Data.define(:a)
begin
  b(Point.new(a: 1)).cycle(2)
rescue NoMethodError => e
  puts e.message
end
