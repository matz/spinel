# A site floor the re-narrow resets holds where its Array reaches an ivar an
# RBS annotation pins to the same type. `touch` takes both `@pr_buf` and `r`,
# so the floor's Array may be `r`, and `ctx.keep = r` stores `r` into
# `@keep`, pinned to Array[Float] in another class. The binding graph took
# a pinned ivar for one it could not follow, so the floor of `@pr_buf` stayed
# general, `resid` (read off `ctx.resid`) read boxed, `hz[j] += resid[j]`
# made `hz` the general Array, and passing the Array[Float] `@hr` to it was
# refused.
class Node
  attr_reader :value, :leaf
  def initialize = (@value = 0.5; @leaf = true)
end

class Ctx
  # @rbs @keep: Array[Float]

  attr_accessor :resid, :keep
end

module Tree
  def self.fill(ctx, hz, n)
    b = 0
    while b < n
      hz[b] = 0.0
      b += 1
    end
    resid = ctx.resid
    j = 0
    while j < n
      hz[j] += resid[j]
      j += 1
    end
    0
  end
end

class Forest
  # @rbs @hr: Array[Float]

  #: (Store store) -> Integer
  def snapshot_into(store)
    store.add_draw(@roots)
  end

  def initialize(m, n)
    @m = m
    @n = n
    @hr = Array.new(n, 0.0)
    @pr_buf = Array.new(n, 0.0)
    @roots = []
    i = 0
    while i < m
      @roots << Node.new
      i += 1
    end
  end

  def walk(node, r)
    pr = @pr_buf
    if node.leaf
      v = node.value
      i = 0
      while i < @n
        pr[i] = r[i] + v
        i += 1
      end
    end
    0
  end

  def touch(a) = a.size

  def backfit(ctx, r)
    touch(@pr_buf)
    touch(r)
    ctx.keep = r
    Tree.fill(ctx, @hr, @n) unless ctx.resid.nil?
    j = 0
    while j < @m
      walk(@roots[j], r)
      ctx.resid = @pr_buf
      j += 1
    end
    @hr.sum
  end
end

class Store
  def add_draw(roots) = roots.size
end

ctx = Ctx.new
f = Forest.new(2, 4)
r = Array.new(4, 1.0)
p f.backfit(ctx, r)
p f.backfit(ctx, r)
p f.snapshot_into(Store.new)
