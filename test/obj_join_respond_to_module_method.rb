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
# respond_to? on an Integer
p 5.respond_to?(:to_int)
# respond_to? on a parameter that sees any value
def conv(v) = v.respond_to?(:to_int) ? v.to_int : -1
p conv(7), conv("x"), conv(hs[0].model)
# respond_to? on a joined value
p hs.map { |h| h.model.respond_to?(:score) }
# a method lookup on a module
module Reg
  def self.dispatch(x) = x * 2
end
m = Reg.method(:dispatch)
p m.call(21)
