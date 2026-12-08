# A site floor set through a store of a value boxed while the fixpoint ran
# is reset by the re-narrow even where an ivar the site's Array goes into
# has another writer that stores an empty `[]`. `pr[0] = v` stored a `v`
# read off a parameter that narrows only after the fixpoint, which made the
# site's group (`pr`, `res_p`, `fit_r`, `@pr_buf`, `@resid`, `@fit_r`) the
# general Array; the re-narrow resets that floor and then checks that every
# Array bound into the group's slots is the site's kind. `@fit_r = []`,
# which infers no kind, counted as an Array of another kind, so the reset
# was taken back and every slot stayed the general Array (infer-test
# checks the C).
class Node
  attr_accessor :value
  def initialize = (@value = 0.0)
end

class Ctx
  attr_accessor :resid, :fit_r
  def initialize = (@fit_r = []; @resid = nil)
end

class Store
  def initialize = (@val = Array.new(0, 0.0))
  def add_draw(roots) = (@val << roots[0].value; 0)
  def total = @val.sum
end

class Forest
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
    ctx.fit_r = @pr_buf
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
    fit_r = ctx.fit_r
    fit_r[1] = res_p[0] - 0.5
    res_p[0] - 0.25
  end
end

f = Forest.new(2)
p f.backfit(Ctx.new)
s = Store.new
f.snapshot_into(s)
p s.total
