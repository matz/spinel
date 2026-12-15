# A block parameter nothing reads, of an iterator on a constant
# (`N.times do |i|`, `LIST.each { |x| }`): the parameter's local is declared
# only once inference binds it, so it is no operator write's slot. The slot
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
hs.each { |h| total += h.model.score(1.5) + h.model.w }
p total
p hs.map { |h| h.model.class }

N_PERM = 3
LIST = [1, 2]
count = 0
N_PERM.times do |pi|
  count += 1
end
LIST.each { |x| count += 1 }
(0...N_PERM).each { |k| count += 1 }
N_PERM.upto(4) { |u| count += 1 }
def passes = N_PERM.times { |pi| nil }
passes
p count

