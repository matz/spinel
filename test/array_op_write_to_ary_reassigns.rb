# An Array operator reads its receiver before the operand's to_ary runs, which here writes the same variable.
class I
  def to_ary = ($i = [9]; GC.start; [2])
end
class St
  def to_ary = ($s = ["n"]; GC.start; ["b"])
end
class Pl
  def to_ary = ($p = [:n, 0]; GC.start; [:b, 1])
end
class Mx
  def to_ary = ($m = [9]; GC.start; ["b"])
end
class Un
  def initialize(v) = @v = v
  def to_ary = ($u = [9]; GC.start; @v)
end
$i = [1]; $i += I.new; p $i
$i = [1, 2]; $i -= I.new; p $i
$i = [1]; $i |= I.new; p $i
$i = [1, 2]; $i &= I.new; p $i
$i = [1]; p $i + I.new, $i
$i = [1, 2]; p $i & I.new, $i
$i = [1, 2]; p $i.difference(I.new), $i
$i = [1, 2]; p $i.union(I.new, I.new), $i
$s = ["a"]; $s += St.new; p $s
$s = ["a"]; $s |= St.new; p $s
$p = [:a, 1]; $p += Pl.new; p $p
$p = [:a, 1]; $p &= Pl.new; p $p
$m = [1]; p $m + Mx.new, $m
$m = [1]; p $m | Mx.new, $m
$u = [1]; p $u + Un.new([2]), $u
$u = [1]; p $u - Un.new([1]), $u
def reset = ($i = [5]; [2])
$i = [1]; p $i + reset, $i
$i = [1]; $i += reset; p $i
class H
  def initialize = @v = [1]
  def to_ary = (@v = [9]; [2])
  def go = (@v += self; @v)
  def go2 = (@v = [1]; [@v + self, @v])
end
h = H.new
p h.go, h.go2
