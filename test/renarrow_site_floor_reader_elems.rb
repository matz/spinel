# A site floor the re-narrow resets where its Array goes into a local
# through an attribute reader (`res_p = ctx.resid`) and the local is the
# receiver of builtins that answer only what its Float elements make: a sum,
# an element, a copy of it or of some elements, or a container of them and
# their arguments' (sum, dup, take, minmax, zip, sort, uniq, first(n), +). The binding graph judged each by the call's type, which for sum was
# still the boxed one from before the re-narrow and for the others an Array,
# and kept the floor general. The ivars stay Array[Float] (infer-test
# checks the C).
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
    p(res_p.sum)
    p(res_p.dup.size)
    p(res_p.take(1).size)
    p(res_p.minmax.size)
    p(res_p.zip([1, 2]).size)
    p(res_p.sort.size)
    p(res_p.uniq.size)
    p(res_p.first(1).size)
    p((res_p + [1.5]).size)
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
