# A store of another kind into a constant's Hash through a value that may
# hold something else (a local that may be nil, a mixed Array element, a
# block or method parameter) widens the constant's Hash, as it does a
# local's or a global's.
H1 = {1 => "a"}
h = H1
h = nil if ARGV.size > 99
h[1] = :x
p H1
H2 = {1 => "a"}
[H2, 1][0][1] = :x
p H2
H3 = {1 => "a"}
[H3, 1][0].store(1, :x)
p H3
H4 = {1 => "a"}
[H4, 1].each { |x| x[1] = :x if x.is_a?(Hash) }
p H4
H5 = {1 => "a"}
def put(h) = h[1] = :x
put([H5, 1][0])
p H5
H6 = {"a" => 1}
g = H6
g = nil if ARGV.size > 99
g["b"] = "s"
p H6
class C
  H = {1 => "a"}
  def self.go = ([H, 1][0][1] = :x)
end
C.go
p C::H
$g = {1 => "a"}
def one = $g
H7 = one
{k: H7, j: 2.5}[:k][1] = :x
p H7, $g
module M
  T = {k: 1}
end
[M::T, nil][0][:j] = "s"
p M::T
