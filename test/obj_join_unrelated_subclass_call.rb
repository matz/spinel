# A slot that holds two subclasses of one class is typed as that class
# when a call on it is defined only in those subclasses, though a third
# subclass that never reaches the slot does not answer it: the value read
# back out of an Array has a builtin beside its classes, and its classes
# are the two subclasses alone.
class Base
  def initialize(n) = @n = n
end
class Forest < Base
  def counts = [@n, 1]
end
class Learner < Base
  def counts = [@n, 2]
end
class Single < Base
  def size = @n
end
class Holder
  def initialize(model) = @model = model
  attr_reader :model
end
hs = [Holder.new(Forest.new(3)), Holder.new(Learner.new(4))]
t = Single.new(5).size
hs.each { |h| t += h.model.counts.sum }
p t
hs.each { |h| p h.model.counts }
p hs.map { |h| h.model.class }
xs = [Single.new(9)]
xs.each { |x| p x.size }
