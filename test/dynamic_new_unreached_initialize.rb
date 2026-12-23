# A `new` on a receiver the analysis cannot pin (`@k.new(...)` in a method
# nothing calls) builds only the classes whose Class object may reach it:
# the initializers of the others take nothing from it, so Holder's model,
# Forest or Learner, stays the one class pointer Base, not a box.
class Ptr
  def initialize(a) = @a = a
end
class Maker
  def initialize(k) = @k = k
  def make(a) = @k.new(Ptr.new(a))
end
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
class Learner < Base; end
class Holder
  def initialize(model) = @model = model
  attr_reader :model
end
class Registry
  def initialize = @h = {}
  def add(x) = (@h[@h.size] = x; @h.size - 1)
  def get(i) = @h[i]
end
R = Registry.new
a = R.add(Holder.new(Forest.new(3)))
b = R.add(Holder.new(Learner.new(4)))
opts = {"k" => "v"}
p R.get(a).model.n + R.get(b).model.n + opts.size
