# An alias group's site floor that went general only through a store of a
# value boxed while the fixpoint ran is reset by the re-narrow. `pr` and
# `res_p` hold the Array `@pr_buf`'s Array.new allocates, so they form one
# group. `pr[0] = v` stored a `v` read off a parameter that narrows only
# after the fixpoint, which made `pr` the general Array, and the site kept
# that kind as its floor. Without the reset the constructor went on answering
# the general Array, and `@snap`, pinned, was refused under --strict-rbs.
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
  def total = @val.sum
end

class Forest
  # @rbs @snap: Array[Float]

  def initialize(m)
    @pr_buf = Array.new(2, 0.0)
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
    ctx.resid = @pr_buf
    leaf(ctx)
  end

  def walk(node)
    pr = @pr_buf
    v = node.value
    pr[0] = v
    0
  end

  def leaf(ctx)
    res_p = ctx.resid
    @snap = [res_p[0]]
    res_p[0] - 0.25
  end
end

f = Forest.new(2)
p f.backfit(Ctx.new)
s = Store.new
f.snapshot_into(s)
p s.total
