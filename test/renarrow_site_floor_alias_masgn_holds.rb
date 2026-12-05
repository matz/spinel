# renarrow_site_floor_alias_holds with the alias made by a multiple
# assignment: `@other, y = @buf, 1` hands `@buf` to `@other`, and `@other
# << "str"` makes it the general Array. The alias widening does not take a
# multiple assignment for an alias, so the re-narrow must leave the site
# floor general rather than reset it; resetting it made `Array.new(2, 0.0)`
# build the Float Array, and the push raised TypeError.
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
    @other, y = @buf, 1
    @other << "str"
  end

end
f = Forest.new(2)
f.foreign(true)
f.backfit(Ctx.new)
f.snapshot_into(Store.new)
