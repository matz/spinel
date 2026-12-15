# A container an ivar of one element kind holds, which an untyped ivar, an
# element or the loaded value itself also holds, comes back from
# Marshal.load as one object, as in CRuby: a change through one reference
# is seen through every other.
class Box
  attr_accessor :ints, :any, :h, :hany

  def initialize
    @ints = [1, 2, 3]
    @any = nil
    @h = {"a" => 1}
    @hany = nil
  end
end

b = Box.new
b.any = b.ints
b.hany = b.h

c = Marshal.load(Marshal.dump(b))
p c.ints, c.any, c.ints.equal?(c.any)
c.ints << 4
p c.any
p c.h.equal?(c.hany)
c.hany["b"] = 2
p c.h

# the container ahead of the object that types it
x = Marshal.load(Marshal.dump([b.ints, b]))
p x[0].equal?(x[1].ints), x[1].any.equal?(x[0])
x[0] << 9
p x[1].ints, x[1].any

# in a Hash's value, and as the loaded value itself
h2 = Marshal.load(Marshal.dump({a: b.h, b: b}))
p h2[:a].equal?(h2[:b].h), h2[:b].hany.equal?(h2[:a])
h2[:a]["z"] = 3
p h2[:b].h, h2[:b].hany
p Marshal.load(Marshal.dump(b.ints))

# two objects sharing one container
class Pair
  attr_accessor :list, :other

  def initialize(list) = (@list = list; @other = nil)
end

shared = [10, 20]
p1 = Pair.new(shared)
p2 = Pair.new(shared)
p2.other = shared
q = Marshal.load(Marshal.dump([p1, p2]))
p q[0].list.equal?(q[1].list), q[1].other.equal?(q[0].list)
q[1].other << 30
p q[0].list
