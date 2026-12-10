# An ivar named as a Struct member, in the Struct's own methods, is beside
# the member for every way the member is declared and the ivar is written
# a String member, and a splat of a constant's symbols
Ss = Struct.new(:pad, "x") { def own = @x; def put(v) = (@x = v) }
s = Ss.new(1, 2)
p s.own, s.put(5), s.x, s.instance_variable_get(:@x)
Mem = [:a, :b]
Sp = Struct.new(*Mem) { def own = @a; def put(v) = (@a = v) }
t = Sp.new(1, 2)
p t.own, t.put(5), t.a

# attr_accessor of a member's name reads and writes the ivar, as the
# Struct's own methods do; the member stays the member
Sa = Struct.new(:x) {
  attr_accessor :x
  def own = @x
  def put(v) = (@x = v)
}
a = Sa.new(7)
p a.x
a.put(9)
p a.x, a.own, a[:x]
a.x = 4
p a.own, a[:x]

# multiple assignment
Sm = Struct.new(:x, :y) do
  def two = (@x, @y = 1, 2)
  def get = [@x, @y, x, y]
  def nest = (@x, (@y, z) = 3, [4, 5]; [@x, @y, z, x, y])
  def rest = (r = (*@x, @y = 4, 5, 6); [r, @x, @y, x])
  def blk(arr) = arr.each_slice(2).map { |pr| @x, @y = pr; [@x, @y] }
end
m = Sm.new(:m, :n)
p m.two, m.get, m.nest, m.rest, m.blk([1, 2, 3, 4]), m

# defined? of an op-assign is an assignment, run or not
Sd = Struct.new(:x) do
  def d1 = defined?(@other ||= 1)
  def d2 = defined?(@x ||= 1)
  def d3 = defined?(@other += 1)
  def d4 = (@x ||= 3; defined?(@x))
end
d = Sd.new(1)
p d.d1, d.d2, d.d3, d.instance_variables, d.d4, d.x, d.instance_variable_get(:@x)

# its targets are written in their order: a setter after the ivar reads
# the ivar's new value, one before it the old
So = Struct.new(:x) do
  attr_reader :seen
  def observed=(v)
    @seen = [@x, v]
  end
  def go = (@x, self.observed = 1, 2; [@x, seen, x])
  def back = (self.observed, @x = 3, 4; [@x, seen, x])
end
o = So.new(:m)
p o.go, o.back
p So.instance_methods(false).sort, So.private_instance_methods(false)
