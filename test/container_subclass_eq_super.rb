# spinel: gc-stress
# super in the == of an Array or Hash subclass is Array's or Hash's own, also behind a !=.
class AS < Array; def ==(o) = super; end
class HS < Hash; def ==(o) = o.is_a?(Hash) && super; end
class PA < Array; def ==(o); $n = ($n || 0) + 1; super; end; end
a = AS.new([1, 2]); b = AS.new([1, 2]); c = AS.new([2.0])
p a == b, a == [1, 2], [1, 2] == a, a == [1, 2.0], a == nil, a == [1], c == [2]
r = AS.new; r << r; p r == r, r == AS.new([1])
h = HS.new; h[:a] = [a]; k = HS.new; k[:a] = [b]
p h == k, k == h, h == {a: [[1, 2]]}, h == 3, h != k, h != {}
x = PA.new([a, "s", nil]); y = PA.new([b, "s", nil])
p x == y, $n, x != y, $n, [x] == [y], $n
class Q; def to_ary = [1, 2]; def ==(o) = true; end
p a == Q.new, a != Q.new
class R2; def ==(o) = true; end
p a == R2.new, AS.new([R2.new]) == [5], AS.new([5]) == [R2.new]
p x.include?(b), a.eql?(b), a.equal?(b)

# a == that may yield, with no block given
class Y; def ==(o)
  yield if block_given?
  o == 3
end; end
class S1 < Y; def ==(o) = super; end
class A2 < Array; def ==(o) = super && o.size < 3; end
class St < String; def ==(o) = super; end
def any(i) = [3, "s", nil, [1], {1 => 2}, [1, 2, 3]][i]
e = HS.new; e[1] = 2; f = A2.new([1]); s = St.new("s"); g = A2.new([1, 2, 3])
6.times { |j| q = any(j); p [Y.new != q, S1.new != q, e != q, f != q, s != q, g != q] }
6.times { |j| q = any(j); p [Y.new == q, S1.new == q, e == q, f == q, s == q, g == q] }
p e != e, f != f, HS.new != HS.new, e != HS.new
