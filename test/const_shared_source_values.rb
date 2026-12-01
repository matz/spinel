# A constant assigned from a method whose value is a local, a parameter or
# its block's value is the same Array as the one the method returned: a
# store of another class through the constant shows through the source, as
# in CRuby.
$a = ["a", "b"]
$f = true
def via_local
  l = $a
  l
end
L1 = via_local
L1[0] = :x
p L1, $a

$b = ["c", "d"]
def local_or_global
  l = ["n"]
  $f ? $b : l
end
L2 = local_or_global
L2[0] = :y
p L2, $b
$f = false
L3 = local_or_global
L3 << :z
p L3

def kept
  l = ["k"]
  $kept = l
  l
end
L4 = kept
L4 << 1
p L4, $kept

$c = ["e"]
$d = ["f", "g"]
def pick(x) = $f ? $d : x
P1 = pick($c)
P1[0] = :p
p P1, $c, $d
def same(x) = x
P2 = same($d)
P2 << :q
p P2, $d
P3 = same(["h"])
P3[0] = 1
p P3

$e = ["i"]
$g = ["j"]
def keyword(x: $g) = x
K1 = keyword(x: $e)
K1[0] = :k
p K1, $e
K2 = keyword
K2 << 2
p K2, $g
$h = ["l"]
def default_value(x = $h) = x
D1 = default_value
D1 << :d
p D1, $h

$i = ["m"]
def outer(y) = inner(y)
def inner(x) = x
O1 = outer($i)
O1[0] = :o
p O1, $i
def count_down(x, n) = n > 0 ? count_down(x, n - 1) : x
$j = ["n"]
R1 = count_down($j, 3)
R1 << :r
p R1, $j
$k = ["o"]
$l = ["p"]
def reassigned(x)
  x = $l if x.size > 1
  x
end
R2 = reassigned($k)
R2 << 3
p R2, $k, $l

top = ["t"]
T1 = same(top)
T1 << :t
p T1, top

$m = ["q", "r"]
def with_block
  yield
  $m
end
B1 = with_block { 1 }
B1[0] = :b
p B1, $m
def block_param(&blk) = $m
B2 = block_param { 2 }
B2 << :c
p B2, $m
$n = ["s"]
def block_value = yield
Y1 = block_value { $n }
Y1[0] = :v
p Y1, $n
$o = ["u"]
$p = ["w"]
def value_or_block(f)
  return $o if f
  yield
end
Y2 = value_or_block(false) { $p }
Y2 << 4
p Y2, $p
Y3 = value_or_block(true) { ["new"] }
Y3 << :n
p Y3, $o

class Box
  attr_reader :items
  def initialize(a) = @items = a
  def pick(other) = other.empty? ? @items : other
  def either(f) = f ? @items : $q
  def local
    t = @items
    t
  end
end
$q = ["x"]
$r = ["y"]
box = Box.new($r)
I1 = box.pick([])
I1 << :i
p I1, $r, box.items
I2 = box.either(false)
I2[0] = 5
p I2, $q
I3 = box.local
I3 << nil
p I3, box.items

# a parameter assigned from itself, and one helper called with two sources
$s = ["z"]
$t = ["y"]
def itself_or(x)
  x = ARGV.length > 5 ? $t : x
  x
end
S1 = itself_or($s)
S1[0] = :s
p S1, $s, $t
def through_local(x)
  y = x
  y = ARGV.length > 5 ? y : $t
  x = y if ARGV.length > 7
  y
end
S2 = through_local($s)
S2 << 6
p S2, $s, $t
$u = ["w"]
$v = ["v"]
def copy_of(x)
  y = x
  y
end
def one_of(f) = f ? copy_of($u) : copy_of($v)
S3 = one_of(false)
S3[0] = :u
p S3, $u, $v
S4 = one_of(true)
S4 << 7
p S4, $u, $v

# a call inside its own argument, and a block that leaves early
$w = ["a"]
N1 = same(same($w))
N1[0] = :n
p N1, $w
$x = ["t"]
N2 = block_value { block_value { $x } }
N2 << :q
p N2, $x
$y = ["b"]
$z = ["c"]
N3 = block_value { next $y if ARGV.length < 5; $z }
N3 << 8
p N3, $y, $z
$aa = ["d"]
$bb = ["e"]
N4 = block_value { break $bb if ARGV.length < 5; $aa }
N4[0] = :x
p N4, $aa, $bb
N5 = with_block { break $aa if ARGV.length < 5 }
N5 << 9
p N5, $aa, $m

# a bare break, a method that calls itself with another source, and a
# `next` in value position
$cc = ["f"]
def after_block
  yield
  $cc
end
N6 = after_block { break if ARGV.length > 5 }
N6[0] = :y
p N6, $cc
$dd = ["g"]
$ee = ["h"]
def again(x, more)
  return again($ee, false) if more
  x
end
N7 = again($dd, true)
N7 << :z
p N7, $dd, $ee
$ff = ["i"]
$gg = ["j"]
N8 = block_value { ARGV.length < 5 ? (next $gg) : $ff }
N8[0] = :w
p N8, $ff, $gg
N9 = block_value { ARGV.length > 5 ? (next $gg) : $ff }
N9 << 10
p N9, $ff, $gg
