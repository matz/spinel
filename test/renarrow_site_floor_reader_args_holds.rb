# A site floor whose Array goes into a local through an attribute reader
# (`res_p = ctx.resid`) stays general where the local is the argument of
# include?, count, member? or any? on an Array of a program's objects: each
# element's `==` is handed the Array itself (any?'s through `Array#===`,
# where the element has to_ary), and Probe's keeps it. A String
# is pushed through what each kept: @buf is the general Array that CRuby's
# push needs (infer-test checks the C).
class Probe
  attr_reader :saved
  def initialize = (@saved = nil)
  def ==(o)
    @saved = o
    false
  end
end
class Probe2
  attr_reader :saved
  def initialize = (@saved = nil)
  def to_ary = []
  def ==(o)
    @saved = o
    false
  end
end
class Ctx
  attr_accessor :resid
  def initialize = (@resid = nil)
end
class Node
  attr_accessor :value
  def initialize = (@value = 0.0)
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
    res_p = ctx.resid
    pr = Probe.new
    [pr].include?(res_p)
    y = pr.saved
    y << "str" if y
    pc = Probe.new
    [pc].count(res_p)
    y = pc.saved
    y << "str" if y
    pm = Probe.new
    [pm].member?(res_p)
    y = pm.saved
    y << "str" if y
    pa = Probe2.new
    [pa].any?(res_p)
    y = pa.saved
    y << "str" if y
    p @buf
    0
  end

  def walk(node)
    pr = @buf
    v = node.value
    pr[0] = v
    0
  end
end

f = Forest.new(2)
p f.backfit(Ctx.new)
f.snapshot_into(Store.new)
