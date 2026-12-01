# A constant assigned from a method that can return more than one shared
# Array (a method defined again, two return paths, a new Array beside a
# global, a singleton method, a long chain, a subclass override, a method
# with a parameter) is the same Array as the source the call returned: a
# store of another class through the constant shows through that source,
# as in CRuby.
$source = ["a", "b"]
def again = ["x"]
def again = $source
AGAIN = again
Object.const_get(["AGAIN"][ARGV.length])[0] = :x
p AGAIN
p $source

$one = ["c", "d"]
$two = ["e", "f"]
$pick = true
def either
  return $one if $pick
  $two
end
FIRST = either
$pick = false
SECOND = either
FIRST[0] = :y
SECOND << :z
p FIRST
p SECOND
p $one
p $two

$set = ["g"]
$unset = nil
def set_or_new = $set || []
def unset_or_new = $unset || []
SET = set_or_new
UNSET = unset_or_new
SET[0] = :s
UNSET[0] = :u
p SET
p $set
p UNSET
p $unset

$kept = ["h", "i"]
$keep = true
def kept_or_new = $keep ? $kept : ["n"]
KEPT = kept_or_new
$keep = false
BUILT = kept_or_new
Object.const_get(["KEPT"][ARGV.length])[1] = :k
BUILT[0] = :b
p KEPT
p $kept
p BUILT
p kept_or_new

$held = ["j"]
OBJ = Object.new
def OBJ.held = $held
HELD = OBJ.held
HELD << :o
p HELD
p $held

$far = ["k"]
def far1 = $far
def far2 = far1
def far3 = far2
def far4 = far3
def far5 = far4
def far6 = far5
def far7 = far6
FAR = far7
FAR[0] = :f
p FAR
p $far

$turns = 0
$loop = ["l"]
def loop_a
  $turns += 1
  return $loop if $turns > 2
  loop_b
end
def loop_b = loop_a
LOOP = loop_a
LOOP << :r
p LOOP
p $loop

$base = ["m"]
$sub = ["n"]
class Base
  def rows = $base
end
class Sub < Base
  def rows = $sub
end
def of_class = (ARGV.length > 5 ? Base.new : Sub.new).rows
OF_CLASS = of_class
OF_CLASS[0] = :c
p OF_CLASS
p $base
p $sub

$even = ["p"]
$odd = ["q"]
def parity(i) = i.even? ? $even : $odd
ODD = parity(3)
ODD << :d
p ODD
p $even
p $odd

x = either
x[1] = 7
p x
p $one
p $two
