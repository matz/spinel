# A site floor whose Array goes into a local through an attribute reader
# (`res_p = ctx.resid`) stays general where a builtin on the local answers
# the Array itself, a memo or an ifnone value that is the Array, the
# receiver of a bang method (`select! || res_p`), or the receiver (to_a), and
# a String is pushed through what it answers: @buf is the general Array that
# CRuby's push needs.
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
    y = res_p.inject(@buf) { |a, e| a }
    y << "str"
    y = res_p.select! { |e| true } || res_p
    y << "str"
    y = res_p.find(-> { @buf }) { |e| false }
    y << "str"
    y = res_p.to_a
    y << "str"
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
