# Regression test for desugar_enum_method_recv refactoring and 9+ Enumerable args to zip/product.
class MyBox
  include Enumerable
  def initialize(vals)
    @vals = vals
  end
  def each(&b)
    @vals.each(&b)
  end
  def check_self
    [count, select { |x| x > 1 }, detect { |x| x == 2 }]
  end
end

b1 = MyBox.new([1, 2])
b2 = MyBox.new([3, 4])
b3 = MyBox.new([5, 6])
b4 = MyBox.new([7, 8])
b5 = MyBox.new([9, 10])
b6 = MyBox.new([11, 12])
b7 = MyBox.new([13, 14])
b8 = MyBox.new([15, 16])
b9 = MyBox.new([17, 18])
b10 = MyBox.new([19, 20])

p [0, -1].zip(b1, b2, b3, b4, b5, b6, b7, b8, b9, b10)
p b1.check_self
p [1, 2, 3].each.with_index.sort { |a, b| b[0] <=> a[0] }
p [1, 2, 3, 4].each_slice(2).each_cons(2).to_a
p [1, 2, 3].each.first

# User-defined #zip must receive the original Enumerable argument, not an Array.
class ZipSink
  def zip(first, *rest)
    [first.class, rest.size]
  end
end
p ZipSink.new.zip(b1, 1, 2, 3, 4, 5, 6, 7, 8)

# Native Array#zip with >8 operands must evaluate all argument expressions
# before enumerating any operand.
class MutBox
  include Enumerable
  def initialize
    @v = 1
  end
  def swap
    @v = 9
    [2]
  end
  def each
    yield @v
  end
end
mb = MutBox.new
p [0].zip(mb, mb.swap, [3], [4], [5], [6], [7], [8], [9])

mb2 = MutBox.new
p MyBox.new([0]).zip(mb2, mb2.swap, [3], [4], [5], [6], [7], [8], [9])
p MyBox.new([0, -1]).zip(b1, b2, b3, b4, b5, b6, b7, b8, b9)
p (1..2).zip(b1, b2, b3, b4, b5, b6, b7, b8, b9)
