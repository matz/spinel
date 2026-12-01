# A global that holds an Array and later another kind of value keeps one
# Array through a store of another class: a push, an index store or a range
# store through the global, or through a constant or a local assigned from
# the global, changes that Array, as in CRuby.
$a = ["a"]
$a << :x
p $a
$a = 5
p $a + 1

$b = ["b"]
$b[0] = :y
p $b
$b = nil
p $b

$c = ["c"]
I = $c
I[0] = :x
p I, $c
$c = 5
p $c + 1

$d = ["d"]
J = $d
J << 1
p J, $d
$d = "s"
p $d

$e = ["e"]
i = $e
i[0] = 2.5
p i, $e
$e = :sym
p $e

$g = ["g", "h"]
$g[0..0] = [:r]
$g[1, 1] = 2
p $g
$g = nil
p $g

class K
  @@a = ["k"]
  def self.a = @@a
  def self.set = @@a = 5
  L = @@a
  L[0] = :x
  p L, @@a
end
K.set
p K.a + 1

# a target of a multiple assignment
$source = ["a"]
$m, other = $source, 0
$m = 1 if ARGV.length > 5
$m[0] = :x
p $m, $source, other

class M
  @@m, @@n = $source, 0
  def self.set = @@m = 1
  def self.m = @@m
  @@m << 2
end
p $source, M.m
M.set
p M.m

# a target that takes an element of a method's Array
$first = ["f"]
$second = ["s"]
def pair
  return [0, $second] if ARGV.length > 5
  [1, $first]
end
count, $p = pair
$p = 1 if ARGV.length > 5
$p << :x
p $p, $first, $second, count
held = [$second, 2]
$q, size = held
$q = nil if ARGV.length > 5
$q[0] = 7
p $q, $second, size
count, local = pair
local = 1 if ARGV.length > 5
local[0] = :l
p local, $first, count
