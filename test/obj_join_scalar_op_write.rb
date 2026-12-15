# An operator write on a slot of a scalar (an Integer, a Float, a String),
# fed by a call on a joined value whose answer the class facts do not
# follow: the slot calls no class's operator, so the slot that sees two
# subclasses of one class is still typed that class.
class Model
  attr_reader :w
  def initialize(w) = @w = w
  def score(x) = x * @w
end
class Bcf < Model
  def score(x) = x * @w + 1.0
end
class TLearner < Model
  def score(x) = x - @w
end

def fit(i) = i.even? ? Bcf.new(i * 0.5) : TLearner.new(i * 0.25)

class Holder
  attr_reader :model
  def initialize(m) = @model = m
end

hs = (0...4).map { |i| Holder.new(fit(i)) }
total = 0.0
hs.each { |h| total += h.model.score(1.5) + h.model.w }
p total
p hs.map { |h| h.model.class }

# a local
v = hs[0].model.score(2.0)
v += 1.0
p v

# a parameter
def bump(v)
  v += 1.0
  v
end
p bump(hs[0].model.score(16.0))

# a block's local
sum2 = 0.0
hs.each do |h|
  d = h.model.score(1.0)
  d *= 2
  sum2 += d
end
p sum2

# an @ivar
class Stats
  def initialize(x) = @sum = x
  def bump = (@sum += 1.0; self)
  def sum = @sum
end
p Stats.new(hs[1].model.score(3.0)).bump.sum

# a $global
$g = hs[0].model.score(1.0)
$g += 1
p $g

# a @@cvar
class Tally
  @@n = 0.0
  def self.set(x) = @@n = x
  def self.bump = @@n += 1
  def self.n = @@n
end
Tally.set(hs[1].model.score(2.0))
Tally.bump
p Tally.n

# a String local
s = hs[1].model.class.name
s += "!"
p s
