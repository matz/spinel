# A module that includes R and prepends R under a condition: where the
# prepend runs, R goes in front of the module in a class that includes
# it, also where the class included R before; where it does not, the
# module's method calls R's through super.

module Rq; def f = "Rq"; def g = "Rq.g"; end

def on?(n) = n > 0

module Pq
  include Rq
  prepend Rq if on?(1)
  def f = "Pq>" + super
end
module Pn
  include Rq
  prepend Rq if on?(0)
  def f = "Pn>" + super
end
module Pb
  include Rq
  [1].each { prepend Rq }
  def f = "Pb>" + super
end
module P4
  prepend Rq if on?(1)
  def f = "P4>" + super
end

class Cq; include Pq; end
class Cn; include Pn; end
class Cb; include Pb; end
class Eq; include Rq; include P4; end
class Gq; include Pq; def f = "Gq>" + super; end

p Cq.new.f, Cq.new.g, Cq.ancestors.take(3)
p Cn.new.f, Cn.ancestors.take(3)
p Cb.new.f
p Eq.new.f, Eq.ancestors.take(3)
p Gq.new.f
p Cq.new.method(:f).owner, Cn.instance_method(:f).owner
