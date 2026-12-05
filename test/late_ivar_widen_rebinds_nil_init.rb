# An ivar widened after the fixpoint (`@other << "str"` widens `@buf`, an
# arm of `@other`'s value, once both read as Arrays) is handed on to an
# attribute (`ctx.resid = @buf`) whose ivar the class's initialize sets to
# nil. That write's value holds no Array, so it does not keep the ivar
# typed: `@resid`, the local read off it and the Enumerable copy of
# `each_with_index` take the general Array with `@buf`. They kept
# Array[Float], and the String pushed through `@other` raised TypeError.
class Node
  attr_accessor :value
  def initialize = (@value = 0.0)
end

class Ctx
  attr_accessor :resid
  def initialize = (@resid = nil)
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

  def backfit(ctx)
    walk(@roots[0], @buf)
    ctx.resid = @buf
    leaf(ctx)
  end

  def walk(node, pr)
    pr[0] = 1.5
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
