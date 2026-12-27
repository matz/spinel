# zip converts an operand through its to_ary, public or not, and walks its each only without one or on nil from it.
class Yx0
  def initialize(v) = @v = v
  def to_ary = @v
  def each = (yield 7; yield 8)
end
class Tx0
  def to_ary = [3, 4]
  def each = (yield 7; yield 8)
end
class Mx0
  include Enumerable
  def to_ary = [3, 4]
  def each = (yield 7; yield 8)
end
class Ox0
  def each = (yield 7; yield 8)
end
class Ex0
  include Enumerable
  def each = (yield 7; yield 8)
end
def t0 = (p yield) rescue puts("#{$!.class}: #{$!.message}")
t0 { [0, 1].zip(Tx0.new) }
t0 { [0, 1].zip(Mx0.new) }
t0 { [0, 1].zip(Ox0.new) }
t0 { [0, 1].zip(Ex0.new) }
t0 { [0, 1].zip(Yx0.new([3])) }
t0 { [0, 1].zip(Yx0.new(nil)) }
t0 { [0, 1].zip(Yx0.new(5)) }
t0 { [0, 1].zip(Tx0.new, Ox0.new, [9]) }
class Tx1
  def to_ary = [3, 4]
  def each = (yield 7; yield 8)
end
x = [Tx1.new, 1]
p [0, 1].zip(x[0])
a = [[0, 1], 2]
p a[0].zip(Tx1.new)
p a[0].zip(x[0])
[0, 1].zip(Tx1.new) { |r| p r }
class Mx2
  include Enumerable
  def to_ary = [3, 4]
  def each = (yield 7; yield 8)
end
class Ex2
  include Enumerable
  def each = (yield 7; yield 8)
end
class Tx2
  def to_ary = [3, 4]
  def each = (yield 7; yield 8)
end
def t2 = (p yield) rescue puts("#{$!.class}: #{$!.message}")
t2 { [0, 1].product(Mx2.new) }
t2 { [0, 1].product(Tx2.new) }
t2 { [0, 1].product(Ex2.new) }
t2 { Ex2.new.zip(Mx2.new) }
t2 { (0..1).zip(Mx2.new) }
t2 { { a: 1 }.zip(Tx2.new) }
t2 { [0, 1].each.zip(Tx2.new) }
class Pvx3
  include Enumerable
  def each = (yield 7; yield 8)
  private def to_ary = [3, 4]
end
class Rdx3
  attr_reader :to_ary
  def initialize(v) = @to_ary = v
  def each = (yield 7; yield 8)
end
class Subx3 < Array
  def to_ary = [:no]
end
S = Struct.new(:a, :b)
class Ordx3
  def initialize(n) = @n = n
  def to_ary = (puts "ary #{@n}"; nil)
  def each = (puts "each #{@n}"; yield @n)
end
def t3 = (p yield) rescue puts("#{$!.class}: #{$!.message}")
t3 { [0, 1].zip(Pvx3.new) }
t3 { [0, 1].zip(Rdx3.new([1])) }
t3 { [0, 1].zip(Rdx3.new(nil)) }
t3 { [0, 1].zip(Subx3[1, 2]) }
t3 { [0, 1].zip(S.new(1, 2)) }
b = [Pvx3.new, Rdx3.new([1]), Subx3[1, 2], S.new(1, 2), 3..4, { k: 1 }, [9]]
b.each { |x| t3 { [0, 1].zip(x) } }
t3 { ["a"].zip(*b) }
t3 { [0].zip(Ordx3.new(1), Ordx3.new(2)) }
t3 { [0].zip(*[Ordx3.new(1), Ordx3.new(2)]) }
