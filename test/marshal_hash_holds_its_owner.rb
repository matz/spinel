# A Hash that holds an object whose ivar is that Hash loads with every pair:
# the ivar, typed as a Hash of one kind of key, took its copy when the object
# was read, of the pairs read before it.
class Box
  attr_accessor :h
  def initialize; @h = {"a" => 1, "b" => "x"}; end
end
class Pair
  attr_reader :h, :g
  def initialize(b)
    @h = b.h
    @g = b.h
  end
end

b = Box.new
b.h["me"] = b
b.h["z"] = 5
c = Marshal.load(Marshal.dump(b.h))
p c.size, c.keys
o = c["me"]
if o.is_a?(Box)
  p o.h.size, o.h.equal?(c), o.h["me"].equal?(o)
  o.h["new"] = 1
  p c.size
end

# two objects, and two ivars of one of them
b = Box.new
b.h["one"] = b
b.h["two"] = Pair.new(b)
b.h["last"] = [1, 2]
c = Marshal.load(Marshal.dump(b.h))
p c.keys, c["last"]
o, q = c["one"], c["two"]
p o.h.equal?(c) if o.is_a?(Box)
p q.h.equal?(c), q.g.equal?(c), q.g.size if q.is_a?(Pair)

# a Hash inside the one that closes the cycle
b = Box.new
b.h["in"] = {"deep" => b, "after" => 1}
b.h["end"] = 2
c = Marshal.load(Marshal.dump(b.h))
p c.keys, c["in"].keys
o = c["in"]["deep"]
p o.h.equal?(c), o.h["end"] if o.is_a?(Box)

# the object dumped first, as before
c = Marshal.load(Marshal.dump(b))
p c.h.keys, c.h["in"]["deep"].equal?(c)

# with a default value
b = Box.new
b.h.default = "none"
b.h["me"] = b
b.h["z"] = 5
c = Marshal.load(Marshal.dump(b.h))
p c.size, c["nothing"]
o = c["me"]
p o.h["nothing"], o.h.size if o.is_a?(Box)

# a Struct's member
Rec = Struct.new(:h)
h = {"a" => 1, "b" => "x"}
h["owner"] = Rec.new(h)
h["tail"] = 1
c = Marshal.load(Marshal.dump(h))
o = c["owner"]
p c.keys
p o.h.keys, o.h.equal?(c) if o.is_a?(Rec)

# ... and one held by an Array beside the Hash
r = Rec.new(h)
c = Marshal.load(Marshal.dump([h, r]))
q = c[1]
p q.h.equal?(c[0]), q.h.size if q.is_a?(Rec)

# a Hash subclass's own record
class Bag < Hash; end
class Own
  attr_accessor :h
  def initialize(h) = @h = h
end
h = Bag.new
h["a"] = 1
h["me"] = Own.new(h)
h["z"] = "end"
c = Marshal.load(Marshal.dump(h))
o = c["me"]
p c.class, c.keys
p o.h.keys, o.h.equal?(c) if o.is_a?(Own)

# a Struct of more members, which are set all together
Many = Struct.new(:name, :h, :n, :list)
h = {"a" => 1, "b" => "x"}
list = [1, 2]
h["owner"] = Many.new("me", h, 3, list)
h["tail"] = 1
h["again"] = Many.new("you", h, 4, list)
c = Marshal.load(Marshal.dump(h))
o = c["owner"]
q = c["again"]
p c.keys
if o.is_a?(Many) && q.is_a?(Many)
  p o.h.keys, o.h.equal?(c), o.name, o.n, o.list
  p q.h.equal?(c), q.name, q.list.equal?(o.list)
end

# ... and one whose Array the load holds elsewhere too
c = Marshal.load(Marshal.dump([Many.new("s", {"k" => "v", "i" => 1}, 1, list), list]))
o = c[0]
p o.list.equal?(c[1]), o.list, o.name, o.h if o.is_a?(Many)

# an Array of objects that each hold it
class Sib
  def initialize(v) = @v = v
  def sibs=(l); @sibs = l; end
  def sibs = @sibs
end
l = [Sib.new(1), Sib.new(2), Sib.new(3)]
l.each { |s| s.sibs = l }
c = Marshal.load(Marshal.dump(l))
p c.size, c[0].sibs.size, c[0].sibs.equal?(c)

# an ivar beside a Struct's members, of a Range subclass and of a Time's
class Rich < Struct.new(:tag); attr_accessor :h; end
class Span < Range; attr_accessor :h; end
class Moment < Time; attr_accessor :h; end
h = {"a" => 1, "b" => "x"}
s = Rich.new("s")
s.h = h
n = Span.new(1, 3)
n.h = h
t = Moment.at(5)
t.h = h
h["rich"] = s
h["span"] = n
h["moment"] = t
h["tail"] = 1
c = Marshal.load(Marshal.dump(h))
p c.keys
o = c["rich"]
p o.h.keys, o.h.equal?(c), o.tag if o.is_a?(Rich)
o = c["span"]
p o.h.size, o.h.equal?(c), o.to_a if o.is_a?(Span)
o = c["moment"]
p o.h.size, o.h.equal?(c), o.to_i if o.is_a?(Moment)

# a member a marshal_load changed keeps the change
class Hook
  def initialize(r) = @r = r
  def marshal_dump = @r
  def marshal_load(r)
    @r = r
    r.name = "changed" if r.is_a?(Many)
  end
end
h = {"a" => 1, "b" => "x"}
m = Many.new("original", h, 1, [1])
h["owner"] = m
h["hook"] = Hook.new(m)
c = Marshal.load(Marshal.dump(h))
o = c["owner"]
p o.name, o.h.keys, o.h.equal?(c) if o.is_a?(Many)
