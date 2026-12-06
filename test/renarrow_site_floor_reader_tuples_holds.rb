# A site floor whose Array goes into a local through an attribute reader
# (`res_p = ctx.resid`) stays general where a blockless combinator on the
# local (combination, permutation and their repeated forms) answers an
# Enumerator: on a typed Array its tuples are an Enumerator whose source is
# the receiver, a holder of its Array that no edge follows (infer-test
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
    en = res_p.combination(1)
    p en.size
    p en.to_a.size
    en = res_p.permutation(1)
    p en.size
    p en.to_a.size
    en = res_p.permutation
    p en.size
    p en.to_a.size
    en = res_p.repeated_combination(1)
    p en.size
    p en.to_a.size
    en = res_p.repeated_permutation(1)
    p en.size
    p en.to_a.size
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
