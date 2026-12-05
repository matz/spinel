# An Array parameter an element write would make general only through a
# value boxed while the fixpoint ran keeps the caller's kind. `hz[j] +=
# resid[j]` adds a Float read off `ctx.resid`, which narrows to the
# Array[Float] `@pr_buf` only after the fixpoint (it is assigned after the
# call, and `@roots` goes through a method of another class first). The
# write used to make `hz` the general Array for good, and the Array[Float]
# `@hr` could no longer be passed to the general Array `fill` mutates: the
# program was refused.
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
