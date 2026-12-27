# An Array operator's operand whose to_ary answers nil, always or at times, is a TypeError; <=> answers nil.
class N
  def to_ary = nil
end
class V
  def to_ary
  end
end
class W
  def initialize = @w = 1
  def to_ary
    nil
  end
end
class Sub < N
  def to_ary = [5]
end
class Late
  def initialize = @v = nil
  def set = (@v = [4]; self)
  def to_ary = @v
end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
e { [0] + N.new }
e { [0] - V.new }
e { [0] | W.new }
e { ["a"] & N.new }
e { [0].concat(N.new) }
e { [0] <=> N.new }
e { [0].replace(V.new) }
e { [0].union(N.new, [1]) }
e { [0].difference(W.new) }
e { [0].product(N.new) }
e { [0].zip(N.new) }
e { a = [0]; a += N.new; a }
e { [0] + Sub.new }
e { [0] + Late.new.set }
[N.new, Sub.new].each { |o| e { [0] + o } }
e { [[1], N.new].flatten.size }
class LateB
  def initialize(v) = @v = v
  def to_ary = @v
end
class Mb
  def initialize(f) = @f = f
  def to_ary = (@f ? [4] : nil)
end
x = LateB.new(nil)
e { [0] + x }
x = LateB.new([3])
e { [0] + x }
e { [0] + Mb.new(true) }
e { [0] + Mb.new(false) }
e { [0] - Mb.new(false) }
e { [0] | Mb.new(false) }
e { [0].concat(Mb.new(false)) }
e { [0].replace(Mb.new(false)) }
e { [0] <=> Mb.new(false) }
e { [0].product(Mb.new(false)) }
e { [0].zip(Mb.new(false)) }
e { [0].union(Mb.new(false), [1]) }
