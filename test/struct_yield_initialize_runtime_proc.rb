# A Struct's yielding initialize given a proc known only at run time:
# `S.new(a, &pr)`, the same through a method that forwards its block, and a
# `k.new(*args, &blk)` on a class value. The body runs with its yields
# calling the proc, as CRuby runs it.
Pt = Struct.new(:x, :y) do
  def initialize(*a)
    super(*a)
    yield self if block_given?
  end
end
Pair = Data.define(:a, :b) do
  def initialize(a:, b: 0)
    super(a: a, b: block_given? ? yield(b) : b)
  end
end
class Plain
  def initialize(a, b) = (@a = a; @b = b)
  def to_s = "Plain(#{@a},#{@b})"
end
def bump(o) = o.y = -o.y
pr = proc { |o| o.x += 10 }
none = nil
lam = ->(o) { o.y *= 3 }
p Pt.new(1, 2, &pr)
p Pt.new(1, 2, &none)
p Pt.new(1, 2, &lam)
p Pt.new(4, 5, &method(:bump))
def mk(*a, &b) = Pt.new(*a, &b)
p mk(5, 6, &pr)
p mk(5, 6)
def build(k, *args, &blk) = k.new(*args, &blk)
p build(Pt, 1, 2, &pr)
p build(Pt, 3, 4)
puts build(Plain, 1, 2).to_s
dbl = proc { |v| v * 2 }
p Pair.new(a: 1, b: 4, &dbl)
p Pair.new(a: 1)
# The proc is taken after the arguments, as CRuby takes a block argument:
# an argument that assigns the variable the block reads hands the new proc.
# A splat into a String rest parameter.
N = Struct.new(:name, :tags) do
  def initialize(name, *tags)
    super(name.upcase, tags.join(","))
    yield self if block_given?
  end
end
class Holder
  def run
    @pr = proc { |o| o.x += 10 }
    other = proc { |o| o.x += 100 }
    p Pt.new((@pr = other; 1), &@pr)
    pr = proc { |o| o.x += 1 }
    p Pt.new((pr = other; 2), &pr)
  end
end
Holder.new.run
def mk2(k, *a) = k.new(*a)
words = ["b", "c"]
p N.new("a", *words)
p mk2(N, "q", "r")
up = proc { |o| o.tags += "!" }
p N.new("z", *words, &up)
