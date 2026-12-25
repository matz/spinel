# spinel: gc-stress
# With Integer's == reopened, a subclass's own == and != give the result of the call,
# and a search or === of the same object asks neither.
class Integer; def ==(o) = o.equal?(self); end
class N < Array; def ==(o) = false; end
class M < Hash; def ==(o) = false; end
a = N.new([1, 2]); h = M.new; h[1] = 2
[a, h].each do |x|
  l = [x, 3, nil]
  p l.include?(x), l.index(x), l.rindex(x), l.count(x), l.dup.delete(x).equal?(x), l == [x, 3, nil]
  p x == x, x != x
end

class A < Array
  def ==(o) = :equal
  def !=(o) = :differs
end
class B < Array; def ===(o) = :teq; end
class C < Array; def ==(o) = nil; end
class K < Hash
  def ==(o) = :hequal
  def !=(o) = :hdiffers
end
class L < Array; def !=(o) = :only; end
k = K.new; k[1] = 1
v = [A.new([1]), B.new([1]), C.new([1]), k, L.new([1]), 5, [1], { 1 => 1 }]
v.each { |x| v.each { |y| p [x == y, x != y, x === y, (case y when x then 1 else 2 end)] } }
