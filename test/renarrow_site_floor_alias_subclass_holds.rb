# renarrow_site_floor_alias_holds with the alias in a subclass's method:
# `@other = @buf` in Sub reads Sub's own slot of `@buf`, which the alias
# widening pairs with `@other` before the classes share it, so `@other <<
# "str"` leaves `@other` the String Array beside Forest's Float Array `@buf`
# when the re-narrow looks. The site floor must stay general, as for the
# alias in Forest itself; resetting it made `Array.new(2, 0.0)` build the
# Float Array an ivar holding the general one could not take (TypeError).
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

  def foreign(use) = nil

  def leaf(ctx)
    res_p = ctx.resid
    res_p.each_with_index { |x, i| p [x, i] }
  end
end
class Sub < Forest
  def foreign(use)
    @other = @buf
    @other << "str"
  end
end
f = Sub.new(2)
f.foreign(true)
f.backfit(Ctx.new)
f.snapshot_into(Store.new)
