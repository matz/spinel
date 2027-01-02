# A push called on a push's value (`a << x << y`) adds to the same Array,
# and so does a read called on one.
class P
  attr_reader :n
  def initialize(n) = @n = n
end
class R < P; end
class Z; def n = :z; end

AS = [P.new(1)]
AS << P.new(2) << P.new(3)
p AS.size, AS.sum(&:n), AS[1].n

def reads
  cs = [P.new(1)]
  p((cs << P.new(2)).size)
  cs.push(P.new(3)).push(P.new(4), P.new(5))
  (cs << P.new(6)).each { |x| print x.n, " " }
  puts
  p (cs << P.new(7)).map { |x| x.n + 1 }, (cs << P.new(8)).first.n, (cs << P.new(9))[1].n
  p (cs << P.new(10)).pop.n, cs.size
  200.times { |i| cs << P.new(i) << P.new("s" * i); GC.start if i % 50 == 0 }
  p cs.size, cs[-1].n.size
end
reads

class Held
  def initialize = @held = []
  def add(a, b)
    @held << a << b
    self
  end
  def all = @held.map(&:n)
end
p Held.new.add(P.new(1), P.new(2)).add(P.new(3), P.new(4)).all

# another class, an Integer or nil at the end of the chain
def mixed
  a = [P.new(1)]
  a << P.new(2) << 7
  b = [P.new(1)]
  b << P.new(2) << Z.new
  c = [P.new(1)]
  c << P.new(2) << R.new(3)
  d = [P.new(1)]
  d << P.new(2) << nil
  p a.last, b.map(&:n), c.map { |x| [x.class, x.n] }, d.size, d.last.nil?
end
mixed

# the chain's value leaves: a method's, a local's, a block's
def value_of(as) = as << P.new(5) << P.new(6)
def leaves
  as = [P.new(1)]
  bs = (value_of(as) << P.new(7))
  p bs.size, bs.equal?(as), as.last.n
  xs = [1, 2].map { |i| as << P.new(i) << P.new(i + 1) }
  p xs[0].size
  fs = [P.new(1)].freeze
  begin; fs << P.new(2) << P.new(3); rescue => e; p e.class; end
end
leaves
