# A site floor the re-narrow resets where its Array goes into a local
# through an attribute reader (`res_p = ctx.resid`) and the local is read
# only by a builtin (`res_p.size`). `pr[0] = v` stores a Float that reads
# boxed until the fixpoint settles, which made `pr` and its group's floor
# the general Array; the re-narrow resets it. The binding graph read the
# local's read as the type it had in a round of the re-narrow (unknown), so
# the plan took `size` for a call it cannot list and kept the floor
# general. The ivars stay Array[Float] (infer-test checks the C).
class Ctx
  attr_accessor :resid
  def initialize = (@resid = nil)
end
class Node
  attr_accessor :value
  def initialize = (@value = 0.0)
end

class Store
  def initialize = (@val = Array.new(0, 0.0))
  def add_draw(roots) = (@val << roots[0].value; 0)
end

class Forest
  def initialize(m)
    @buf = Array.new(2, 0.0)
    @roots = []
    i = 0
    while i < m
      @roots << Node.new
      i += 1
    end
  end

  def snapshot_into(store) = store.add_draw(@roots)

  def backfit(ctx)
    walk(@roots[0])
    ctx.resid = @buf
    res_p = ctx.resid
    res_p.size
  end

  def walk(node)
    pr = @buf
    v = node.value
    pr[0] = v
    0
  end
end

f = Forest.new(2)
p f.backfit(Ctx.new)
f.snapshot_into(Store.new)
