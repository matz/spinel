# A block passed to each_slice, each_cons or upto on a boxed Array, Hash, Range or Integer runs the builtin's
# method, not one Object or Kernel has by the name
class Object
  def each_slice(n, &b) = :own
  def upto(n, &b) = :own
end
module Kernel
  def each_cons(n, &b) = :own
end
r = []
blk = proc { |x| r << x }
[[1, 2, 3], {a: 1, b: 2}, (1..3), :sym].each { |v| p v.each_slice(2, &blk), v.each_cons(2, &blk) if v }
[1, nil].each { |v| p v.upto(3, &blk) if v }
p r
def go(v, &b) = v.each_slice(2, &b)
r = []
p go([1, 2, 3]) { r << _1 }, r
# an instance variable's receiver that turns out to be the program's object
class Obj1; end
vs = [[], Obj1.new]
CB = proc { 5 }
[1].each { @x = vs[1]; p @x.each_cons(2, &CB) }
