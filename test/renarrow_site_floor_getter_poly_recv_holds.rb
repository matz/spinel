# A site floor stays general where a getter's call hands its Array to a
# call whose receiver may be a builtin's as well as a program class's
# (`x = use ? [] : Bag.new; x.push(get_buf)`, `def get_buf = @buf`): the
# binding graph follows the getter's value into Bag#push's parameter only,
# and the Array's push stores it as an element, where `x[0] << "str"`
# pushes a String into it. Taking the call as the ivar's read let it skip
# the check a direct `x.push(@buf)` gets, so the floor was reset and the
# each_with_index copy raised TypeError.
class Bag
  def push(a)
    a.size
  end
end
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
  def get_buf = @buf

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
    x = use ? [] : Bag.new
    x.push(get_buf)
    x[0] << "str" if use
  end
end

f = Forest.new(2)
f.foreign(true)
f.backfit(Ctx.new)
f.snapshot_into(Store.new)
