# A walk with a block answers the receiver it started on, even where the block
# assigns another value to the variable that held it.
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def succ = V.new(@n + 1)
  def <=>(o) = @n <=> o.n
  def inspect = "V#{@n}"
end
one = V.new(1)..V.new(3)
two = V.new(7)..V.new(8)

r = one
x = r.reverse_each { r = two }
p x, x.equal?(one), r
r = one
p(r.each_entry { r = two })
r = one
p(r.each_slice(2) { r = two })
r = one
p(r.each_cons(2) { r = two })
r = one
p(r.each_with_index { r = two })
r = one
p(r.each { r = two })
r = one
p(r.reverse_each { |v| r = two; break v if v.n == 9 })
r = one
p(r.reverse_each { |v| r = two; break v if v.n == 2 })

s = "a".."c"
p(s.reverse_each { s = "x".."y" })
s = "a".."c"
p(s.each_slice(2) { s = "x".."y" })
i = 1..3
p(i.reverse_each { i = 7..8 })
f = 1..3
p(f.each_slice(2) { f = 7..8 })
h = { a: 1 }
p(h.each_slice(1) { h = { b: 2 } })
h = { a: 1 }
p(h.each_with_index { h = { b: 2 } })
h = { a: 1 }
p(h.reverse_each { h = { b: 2 } })
a = [1, 2, 3]
p(a.each_slice(2) { a = [9] })

class Holder
  def initialize(r) = @r = r
  def walk(o) = @r.reverse_each { @r = o; GC.start }
  def now = @r
end
o = Holder.new(one)
p o.walk(two), o.now
$g = "a".."c"
p($g.reverse_each { $g = "x".."y" }, $g)

class Bag
  include Enumerable
  def initialize(*v) = @v = v
  def each(&b) = @v.each(&b)
  def inspect = "Bag#{@v}"
end
b = Bag.new(1, 2)
p(b.reverse_each { b = Bag.new(3) })
b = Bag.new(1, 2)
p(b.each_with_index { b = Bag.new(3) })
