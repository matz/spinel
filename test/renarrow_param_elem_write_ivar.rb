# The caller's Array follows the parameter back. With no declaration on
# `@hr`, the write that made `hz` general while `resid` read boxed made
# `@hr` the general Array with it (the binding widens what the caller
# passes). Settling the store after the fixpoint leaves both Array[Float];
# had only `hz` been set back, `@hr` would have been copied into it and
# `fill`'s writes lost (prints 0.0, 0.0).
class Node
  attr_reader :value, :leaf
  def initialize = (@value = 0.5; @leaf = true)
end

class Ctx
  attr_accessor :resid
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

  def backfit(ctx, r)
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
