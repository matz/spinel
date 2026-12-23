# Marshal.dump writes an object with a marshal_dump as CRuby does, a `U`
# record of its class and what marshal_dump answers, and Marshal.load makes a
# new object of the class and hands that to its marshal_load
class Point
  attr_reader :x, :y
  def initialize(x, y) = (@x = x; @y = y)
  def marshal_dump = [@x, @y]
  def marshal_load(a) = (@x, @y = a)
end
s = Marshal.dump(Point.new(1, 2))
p s
pt = Marshal.load(s)
p [pt.class, pt.x, pt.y]

# shared: the object is linked, not written twice
o = Point.new(3, 4)
a = Marshal.load(Marshal.dump([o, o]))
p a[0].equal?(a[1]), a[1].x

# optional parameters take their defaults
class Opt
  attr_reader :v
  def initialize(v) = @v = v
  def marshal_dump(scale = 10) = @v * scale
  def marshal_load(d, div = 10) = @v = d / div
end
p Marshal.load(Marshal.dump(Opt.new(7))).v

# a subclass dumps through the method it inherits, under its own name
class Point3 < Point
end
q = Marshal.load(Marshal.dump(Point3.new(5, 6)))
p [q.class, q.x, q.y]

# an ivar Marshal could not write itself
class Holder
  attr_reader :name, :fn
  def initialize(name) = (@name = name; @fn = proc { name })
  def marshal_dump = @name
  def marshal_load(n) = (@name = n; @fn = proc { n.upcase })
end
h = Marshal.load(Marshal.dump(Holder.new("abc")))
p h.name, h.fn.call

# no marshal_load to load it through
class DumpOnly
  def marshal_dump = 1
end
d = Marshal.dump(DumpOnly.new)
p d
begin
  Marshal.load(d)
rescue TypeError => e
  p e.message
end

# a load alone: the record CRuby writes for a class this program never makes
class Pair
  attr_reader :l, :r
  def marshal_load(a) = (@l, @r = a)
end
pr = Marshal.load("\x04\bU:\tPair[\ai\x06i\a".b)
p [pr.class, pr.l, pr.r]
