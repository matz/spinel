# An element write through a parameter waits for the re-narrow when its
# value reads boxed (`pr[0] = v`, `v` off an attribute), so `@buf` reads as
# Array[Float] until the alias widening makes it general after the
# fixpoint (`@other << "str"`, `@buf` an arm of `@other`'s value). The
# slots bound from `@buf` meanwhile -- an attribute's ivar its initialize
# sets to nil, the local read off it and the Enumerable copy of
# `each_with_index` -- take the general Array with it. They kept
# Array[Float], and the String pushed through `@other` raised TypeError.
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
    walk(@roots[0], @buf)
    ctx.resid = @buf
    leaf(ctx)
  end

  def walk(node, pr)
    v = node.value
    pr[0] = v
    0
  end

  def foreign(use)
    @other = (use && @buf) || Array.new(2, 0.0)
    @other << "str"
  end

  def leaf(ctx)
    res_p = ctx.resid
    res_p.each_with_index { |x, i| p [x, i] }
  end
end

f = Forest.new(2)
f.foreign(true)
f.backfit(Ctx.new)
f.snapshot_into(Store.new)
