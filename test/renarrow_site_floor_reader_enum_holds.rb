# A site floor whose Array goes into a local through an attribute reader
# (`res_p = ctx.resid`) stays general where what the local is handed to
# answers or keeps the Array itself: each_with_index (written in Ruby)
# answers its receiver, each_with_object its memo, an Array literal, push
# and a Hash literal keep it, and fetch answers its default. A String is
# pushed through each: @buf is the general Array that CRuby's push needs
# (infer-test checks the C).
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
    y = res_p.each_with_index { |e, i| }
    y << "str"
    y = res_p.each_with_object(@buf) { |e, a| }
    y << "str"
    y = [res_p][0]
    y << "str"
    y = [1.0].push(res_p).last
    y << "str"
    y = [1.0].fetch(5, res_p)
    y << "str"
    y = { k: res_p }[:k]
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
