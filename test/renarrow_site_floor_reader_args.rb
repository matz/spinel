# A site floor the re-narrow resets where its Array goes into a local
# through an attribute reader (`res_p = ctx.resid`) and the local is an
# argument of a builtin on another Array that keeps none of its arguments
# (include?) or only their elements (`+`, zip, concat), or answers some of
# its receiver's (`-`). The binding graph took no argument of a builtin
# with a receiver, so the floor stayed general. The ivars stay
# Array[Float] (infer-test checks the C).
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
    t = 0.0
    p ([1.0] + res_p).size
    p (res_p + res_p).size
    p [1.0].zip(res_p).size
    p [1.0].concat(res_p).size
    p ([3.0] - res_p).size
    p [1.0].include?(res_p)
    0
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
