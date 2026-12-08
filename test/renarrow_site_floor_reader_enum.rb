# A site floor the re-narrow resets where its Array goes into a local
# through an attribute reader (`res_p = ctx.resid`) and the local is the
# receiver of an Enumerable method written in Ruby (find,
# each_with_object, filter_map, group_by, partition, min_by, max_by). The
# call runs the method's copy, which the binding graph follows into; the
# copy's arm for a call without a block, which never runs for one with a
# literal block, hands the receiver to an Enumerator, so the floor stayed
# general. The ivars stay Array[Float] (infer-test checks the C).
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
    t = 0.0
    p res_p.find { |e| e > 1.0 }
    p res_p.each_with_object([]) { |e, a| a << e }.size
    p res_p.filter_map { |e| e * 2.0 if e > -1.0 }
    p res_p.group_by { |e| e > 1.0 }.size
    p res_p.partition { |e| e > 1.0 }.size
    p res_p.min_by { |e| -e }
    p res_p.max_by { |e| -e }
    p t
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
