# A site floor of an Array held in a local (`buf = Array.new(2, 0.0)`),
# reset by the re-narrow after `pr[0] = node.value` stored a value boxed
# while the fixpoint ran. `Holder#keep(a)` hands the Array on to a class
# variable and pushes a String through it, an alias the alias widening
# does not always follow, so the floor must stay general; resetting it
# made the site build the Float Array and the push landed on a copy.
class Node
  attr_accessor :value
  def initialize = (@value = 0.0)
end
class Ctx
  attr_accessor :resid
  def initialize = (@resid = nil)
end
class Store
  def initialize = (@val = Array.new(0, 0.0))
  def add_draw(roots) = (@val << roots[0].value; 0)
end
def walk(buf, node)
  pr = buf
  pr[0] = node.value
  0
end
def leaf(ctx)
  res_p = ctx.resid
  res_p.each_with_index { |x, i| p [x, i] }
end
class Holder
  def keep(a) = (@@h = a; @@h << "str")
end
def run(use)
  buf = Array.new(2, 0.0)
  roots = [Node.new, Node.new]
  Holder.new.keep(buf)
  walk(buf, roots[0])
  ctx = Ctx.new
  ctx.resid = buf
  leaf(ctx)
  Store.new.add_draw(roots)
end
run(true)
