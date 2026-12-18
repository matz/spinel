# A slot that holds two subclasses of one class is typed as that class
# when a call on it is defined only in the subclasses and the class
# itself is never built: an object read back out of an Array has no class
# fact, and the class no code makes is no receiver of the call.
class Base
  def initialize(n) = @n = n
end
class Forest < Base
  def counts = [@n, 1]
end
class Learner < Base
  def counts = [@n, 2]
end
class Holder
  def initialize(model) = @model = model
  attr_reader :model
end
hs = [Holder.new(Forest.new(3)), Holder.new(Learner.new(4))]
t = 0
hs.each { |h| t += h.model.counts.sum }
p t
hs.each { |h| p h.model.counts }
p hs.map { |h| h.model.class }
