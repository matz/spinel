# A user-defined map that builds its result with `out.push(yield x)`,
# declared in RBS as `-> Array[untyped]`: its yield-inlined copy types the
# local from the block (an Array of Strings, Integers or Floats), while the
# call's result takes the RBS return, the general Array. The copy's answer
# is rebuilt as the general Array where the two differ; handed over as it
# was, the C did not compile. The signatures are inline RBS.

class Gadget
  attr_reader :name
  def initialize(n) = @name = n
end

class Bag
  #: () -> Array[Gadget]
  def items
    [Gadget.new("a"), Gadget.new("b")]
  end

  #: () { (Gadget) -> untyped } -> Array[untyped]
  def map
    out = []
    rows = items
    i = 0
    n = rows.length
    while i < n
      out.push(yield rows[i])
      i += 1
    end
    out
  end
end

def render(bag)
  io = String.new
  io << bag.map do |g|
    s = String.new
    s << g.name
    s
  end.join(",")
  io
end

puts render(Bag.new)

# Integers and Floats out of the block
class Tally
  #: () -> Array[Gadget]
  def items
    [Gadget.new("xy"), Gadget.new("z")]
  end

  #: () { (Gadget) -> untyped } -> Array[untyped]
  def map
    out = []
    items.each { |g| out.push(yield g) }
    out
  end
end

p Tally.new.map { |g| g.name.size }

class Weights
  #: () -> Array[Gadget]
  def items
    [Gadget.new("a"), Gadget.new("b")]
  end

  #: () { (Gadget) -> untyped } -> Array[untyped]
  def map
    out = []
    items.each { |g| out.push(yield g) }
    out
  end
end

p Weights.new.map { |g| g.name.ord / 2.0 }

# an explicit return of the local
class Pack
  #: () -> Array[Gadget]
  def items
    [Gadget.new("p"), Gadget.new("q")]
  end

  #: () { (Gadget) -> untyped } -> Array[untyped]
  def collect
    out = []
    items.each { |g| out.push(yield g) }
    return out if out.size > 1
    []
  end
end

p Pack.new.collect { |g| g.name * 2 }
