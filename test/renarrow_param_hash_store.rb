# A typed Hash parameter a store would widen only through a value boxed
# while the fixpoint ran keeps the caller's kind, as an Array parameter does
# (test/renarrow_param_elem_write.rb). `hz[j] = resid[j]` stores an Integer
# read off `ctx.resid`, which narrows to the Array[Integer] `@pr_buf` only
# after the fixpoint. Widened before that, `hz` stayed the general Hash, the
# declared Hash[Integer, Integer] `@hr` could not be passed to it, and the
# program was refused.
class Node
  attr_reader :value, :leaf
  def initialize = (@value = 2; @leaf = true)
end

class Ctx
  attr_accessor :resid
end

module Tree
  def self.fill(ctx, hz, n)
    resid = ctx.resid
    j = 0
    while j < n
      hz[j] = resid[j]
      j += 1
    end
    0
  end
end

class Forest
  # @rbs @hr: Hash[Integer, Integer]

  #: (Store store) -> Integer
  def snapshot_into(store)
    store.add_draw(@roots)
  end

  def initialize(m, n)
    @m = m
    @n = n
    @hr = {0 => 0}
    @pr_buf = Array.new(n, 0)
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
    @hr
  end
end

class Store
  def add_draw(roots) = roots.size
end

ctx = Ctx.new
f = Forest.new(2, 4)
r = Array.new(4, 1)
p f.backfit(ctx, r)
p f.backfit(ctx, r)
p f.snapshot_into(Store.new)

# a value that stays boxed still widens the parameter and the caller's Hash
class Holder
  def initialize = (@h = {"a" => 1})
  def run(v) = Tool.put(@h, v)
  def show = p(@h)
end

module Tool
  def self.put(h, v)
    h["b"] = v
    0
  end
end

def pick(i) = i.odd? ? 2 : :sym

h = Holder.new
h.run(pick(1))
h.show
h.run(pick(2))
h.show
