# A counter `i += 1` beside a parameter named i in another method and a
# block's own `|i|`: the counter's local holds Integers only, so the slot
# that sees two subclasses of one class is still typed that class.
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
i = 0
while i < 3
  hs.each { |h| total += h.model.score(1.5) + h.model.w }
  i += 1
end
p total
p hs.map { |h| h.model.class }

# a parameter op-written in its own method, called with both subclasses
def bump(n, k)
  k += 1
  n.score(k)
end
p [bump(fit(0), 1), bump(fit(1), 1)]
