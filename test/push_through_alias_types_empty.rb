# A push through a local that only names another slot is a push into that
# slot's Array: the empty `[]` it names takes the pushed kind (not the
# general Array), and so does the name.

# a local naming a local
def local_alias
  a = []
  b = a
  b << 1
  b << 3
  a.sum
end

class Ctx
  attr_reader :elig
  def initialize
    @elig = []
  end

  # a local naming an ivar, pushed into from a block
  def fill(nf)
    ek = @elig
    nf.times { |k| ek << k if k.odd? }
  end
end

# a local naming a reader's ivar
def collect(ctx)
  ek = ctx.elig
  ek << 10
  ek.push(20)
  ek.length
end

# a chain of names
def chain
  a = []
  b = a
  c = b
  c << "q"
  c.push("r")
  a.map(&:upcase)
end

# a second kind through the name still widens the Array it names
def mixed
  a = []
  b = a
  b << 1
  b << :x
  a
end

p local_alias
c = Ctx.new
c.fill(6)
p c.elig.sum
p collect(c)
p c.elig
p chain
p mixed
