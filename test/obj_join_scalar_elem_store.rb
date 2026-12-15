class Model
  def initialize(w) = @w = w
  def score(x) = x * @w
end
class Bcf < Model
  def score(x) = x * @w + 1.0
end
class TLearner < Model
  def score(x) = x * @w * 2.0
end
class Holder
  def initialize(m) = @model = m
  def model = @model
end
def fit(i) = i.even? ? Bcf.new(1.5) : TLearner.new(0.5)
hs = (0...4).map { |i| Holder.new(fit(i)) }
models = []
hs.each { |h| models << h.model }
p models.sum { |m| m.score(1.0) }
# an Integer answer pushed into another array
nums = []
nums << hs[0].model.score(2.0).round
p nums
# a Float answer stored into a Hash
tot = {}
tot[:s] = hs[1].model.score(3.0)
p tot
# a String written to a local that held a joined value
m = hs[2].model
p m.score(1.0)
m = m.class.name
p m
# a Float unshifted into an Array
xs = [0.5]
xs.unshift(hs[3].model.score(1.0))
p xs
