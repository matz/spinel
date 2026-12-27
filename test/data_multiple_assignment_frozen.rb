# a multiple assignment to a Data instance's variable raises FrozenError, in a program which asks no `frozen?`
def t
  yield
  p :no
rescue => e
  p e.class
end
module W
  def mod = (@m, @n = 1, 2)
end
D = Data.define(:q) do
  include W
  def multi = ((@a, @b = 1, 2); :set)
  def splat = ((*@a, @b = 1, 2); :set)
  def nest = ((@a, (@b, @c) = 1, [2, 3]); :set)
  def blk = [1].each { @a, @b = 1, 2 }
  def plain = @a = 1
  def mixed(x = nil) = ((x, @a = 1, 2); x)
  def opw = @a ||= 1
  def loops = (for @a in [1]; end)
end
%i[multi splat nest blk plain mixed opw loops mod].each { |m| t { D.new(1).send(m) } }

class Sub < D
  def sub = ((@c, @d = 1, 2); :set)
end
t { Sub.new(1).sub }
t { Sub.new(1).multi }

G = Data.define(:q) do
  define_method(:dm) { @a, @b = 1, 2 }
end
t { G.new(1).dm }

# `initialize` writes ahead of `super`
F = Data.define(:q) do
  def initialize(q:)
    @early, @late = 1, 2
    super
  end
  def read = [@early, @late]
end
p F.new(1).read
