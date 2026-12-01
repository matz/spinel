# A constant assigned from a method that returns a global Hash is the same
# Hash as the global: a store of another class through the constant shows
# through the global, as in CRuby.
$g = {2 => "b"}
def one = $g
H1 = one
H1[5] = :s
p H1, $g

$h = {1 => "a"}
$i = {3 => "c"}
$f = true
def either = $f ? $h : $i
H2 = either
H2[1] = :x
p H2, $h, $i

$j = {4 => "d"}
def global_or_new = $f ? $j : {6 => "e"}
$f = false
H3 = global_or_new
H3[6] = :y
p H3, $j
$f = true
H4 = global_or_new
H4["k"] = 1
p H4, $j

$k = {"a" => 1}
def string_keyed = $k
H5 = string_keyed
H5["b"] = :s
p H5, $k

$l = {"c" => 2}
$m = {"d" => 3}
def string_either = $f ? $l : $m
H6 = string_either
H6["e"] = 1.5
p H6, $l, $m

$n = {"z" => 2}
def given(o) = o
H7 = given($n)
H7["y"] = nil
p H7, $n

x = one
x[:k] = 2
p x, $g

# two modules' constants of one name are two Hashes
$o = {"z" => 1}
def shared = $o
module First
  ITEMS = shared
  def self.items = ITEMS
end
module Second
  ITEMS = {"b" => 2}
  def self.total = ITEMS.values.sum
end
First::ITEMS["s"] = :sym
p First.items, $o, Second.total, Second::ITEMS
