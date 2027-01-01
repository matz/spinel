# inject(*a) { }, map(*a) { } and the like on a value that may be an object with a method_missing: the object's hook
# takes the call as written, and every other value keeps its own method.
class Num
  def initialize(n) = @n = n
  def method_missing(n, *a, &b) = b ? [:mm, n, a, b.call(1, 2)] : [:mm, n, a]
  def respond_to_missing?(*) = true
end
def fold(v, *a, &b) = v.inject(*a, &b)
def each_one(v, *a, &b) = v.map(*a, &b)
p fold([1, 2], 3) { |x, y| x + y }, fold([1, 2], :+), fold([1, 2], 5, :+), fold(Num.new(1), 3) { |x, y| x + y }
p each_one([1, 2]) { |x| x + 1 }, each_one(Num.new(2), 1, 2) { |x| x }, each_one(Num.new(2)) { |x| x }
p((fold([1], 1, 2, 3) rescue [$!.class, $!.message]))
p((each_one([1], 1) { 1 } rescue [$!.class, $!.message]))
class Obj
  def method_missing(n, *a, &b) = [:mm, n, a]
end
def fold(v, w, *a) = v.inject(*a) { |x, y| w.join(x, y) + [1] }
p fold([1, 2], Obj.new, 3), fold([1, 2, 5], Obj.new), fold(Obj.new, Obj.new, 3)
def each_one(v, w, *a) = v.map(*a) { |x| w.tap_it(x) { |z| z } }
p each_one([1, 2], Obj.new), each_one(Obj.new, Obj.new, 1)
def wh(v, *a)
  v.each(*a) { |x| return x if x == 2 }
  :none
end
p wh([1, 2]), wh([1]), wh(Obj.new, 9)
