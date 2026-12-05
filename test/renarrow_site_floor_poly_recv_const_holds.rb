# renarrow_site_floor_poly_recv_holds with a constant as the receiver
# (`KEEP = cond ? [] : Bag.new; KEEP.push(@buf)`): a constant that holds a
# value is that value, which may be the builtin's Array, not a class of the
# program whose method the binding graph follows. Taking every constant for
# one reset the floor, and `KEEP[0] << "str"` raised TypeError.
class Bag
  def push(a)
    a.size
  end
end
KEEP = ARGV.size == 0 ? [] : Bag.new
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
    leaf(ctx)
  end

  def walk(node)
    pr = @buf
    v = node.value
    pr[0] = v
    0
  end

  def leaf(ctx)
    res_p = ctx.resid
    res_p.each_with_index { |x, i| p [x, i] }
  end

  def foreign(use)
    KEEP.push(@buf)
    KEEP[0] << "str" if use
  end
end

f = Forest.new(2)
f.foreign(true)
f.backfit(Ctx.new)
f.snapshot_into(Store.new)
