# A Method of a method the program adds to Array or String, reaching its
# call through a parameter, an Array element or `(f; m)`, takes the
# arguments the def takes.
class Array
  def two(a, b) = [a, b]
  def pick(a = 0) = a
  def req(a) = [a, size]
  def many(a, *r) = [a, r]
end
class String
  def pick(a = 0) = a
end

def id(x) = x
p id([1].method(:two)).call(1, 2)
am = [1].method(:pick)
p (nil; am).call(4)
p [am][0].call(4)
p id([1].method(:pick)).call
p id([1].method(:pick)).arity
sm = "s".method(:pick)
p (nil; sm).call(5)
rm = [7, 8].method(:req)
p (nil; rm).call(:x)
p [[1].method(:many)][0].call(1, 2, 3)
p am.call(6)
begin
  id([1].method(:two)).call(1)
rescue ArgumentError => e
  p e.message
end
def run(m, *a) = m.call(*a)
p run([2].method(:two), :a, :b)
