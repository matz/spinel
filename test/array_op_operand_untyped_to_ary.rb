# An Array operator, zip or product with an object whose to_ary may answer something other than an Array, or is a reader.
class Rx0
  def initialize(v) = @v = v
  def to_ary = @v
end
n = ARGV.size
p [0] + Rx0.new([1, 2])
p((([0] + Rx0.new(5)) rescue $!.message))
class Rx1
  def initialize(v) = @v = v
  def to_ary = @v
end
n = ARGV.size
p ["a"] + Rx1.new(["b"])
p((["a"] + Rx1.new(nil) rescue $!.message))
class Rx2
  def initialize(v) = @v = v
  def to_ary = @v
end
n = ARGV.size
x = [Rx2.new([1]), [2, 3], Rx2.new(n)]
p [0] + x[0], [0] + x[1]
p((([0] + x[2]) rescue $!.message))
class Rx3
  attr_accessor :v
  def initialize(v) = @v = v
  def to_ary = @v
end
def t = yield.then { p _1 }
def e = (yield; p :none) rescue puts("#{$!.class}: #{$!.message}")
r = Rx3.new([1, "x"])
a = [0, 1]
t { a + r }
t { a - r }
t { a | r }
t { a & r }
t { a <=> r }
t { a.union(r) }
t { a.difference(r) }
t { a.intersection(r) }
t { a.dup.concat(r) }
t { a.dup.replace(r) }
r.v = 5
e { a + r }
e { a | r }
e { a <=> r }
e { a.dup.concat(r) }
e { a.dup.replace(r) }
r.v = nil
e { a + r }
e { a - r }
p((a <=> r))
class Ax4
  attr_reader :to_ary
  def initialize(v) = @to_ary = v
end
p [1] + Ax4.new([2]), ["s"] | Ax4.new(["t"])
class Ox4
  def to_ary(n = 3) = n > 2 ? [n] : n
end
p [1] + Ox4.new
class Qx4
  def to_ary(n) = [n]
end
p(([1] + Qx4.new rescue "#{$!.class}: #{$!.message}"))
class P0x4
  def initialize(v) = @v = v
  private def to_ary = @v
end
p [1.5] + P0x4.new([2]), [1] + P0x4.new(["z"])
class S1x4 < P0x4
  def to_ary = [:sub]
end
x = ARGV.empty? ? S1x4.new(1) : P0x4.new(2)
p [1] + x
class Ix4
  def to_ary = 5
end
p(([1] + Ix4.new rescue "#{$!.class}: #{$!.message}"))
n = ARGV.empty? ? nil : P0x4.new([1])
p(([1] + n rescue "#{$!.class}: #{$!.message}"))
class Zx5
  def initialize(v) = @v = v
  def to_ary = @v
end
class Yx5 < Zx5
  def each = (yield 7; yield 8)
end
p [0, 1].zip(Zx5.new([4, "k"])), [0, 1].zip(Yx5.new(nil)), [0, 1].zip([5], Yx5.new(nil))
p(([0].zip(Zx5.new(3)) rescue "#{$!.class}: #{$!.message}"))
p(([0].zip(Zx5.new(nil)) rescue "#{$!.class}: #{$!.message}"))
p(([0].product(Zx5.new(nil)) rescue "#{$!.class}: #{$!.message}"))
