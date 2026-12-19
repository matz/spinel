# A method that pushes into its parameter fills the Array its caller passes.
# An empty `[]` that is a reader's ivar (`fill(c.elig)`) takes the pushed
# kind, as one held in a local or an ivar the caller reads directly does.

class Ctx
  attr_reader :elig, :pts
  def initialize
    @elig = []
    @pts = []
  end
end

class Pt
  attr_reader :v
  def initialize(v)
    @v = v
  end
end

# a top-level method's parameter, pushed from a block
def fill(x, n)
  n.times { |i| x << i * 2 }
end

# a method of another class, pushing two values
class Filler
  def fill(x, k) = x.push(k, k + 1)
end

def add(list, v) = list << Pt.new(v)

c = Ctx.new
fill(c.elig, 3)
Filler.new.fill(c.elig, 10)
p c.elig, c.elig.sum
add(c.pts, 2)
add(c.pts, 5)
p c.pts.sum(&:v)
