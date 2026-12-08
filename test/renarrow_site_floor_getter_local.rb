# A site floor the re-narrow resets where its Array goes into a local
# through a getter written as a method (`def resid = @resid`), not an
# attr_reader: `res_p = ctx.resid` reads @resid as the reader's call does.
# `pr[0] = v` stores a Float that reads boxed until the fixpoint settles,
# which made `pr` and its group's floor the general Array; the re-narrow
# resets it. The binding graph followed only attr_reader calls, so the
# getter's read of @resid went where no edge followed and the floor stayed
# general. The ivars stay Array[Float] (infer-test checks the C).
class Ctx
  def resid = @resid
  def resid=(v)
    @resid = v
  end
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
