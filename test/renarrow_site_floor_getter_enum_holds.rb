# A site floor whose Array goes into a local through a getter on self
# (`x = get_buf`) stays general where an Enumerable method written in Ruby
# answers it: each_with_index answers its receiver, each_with_object its
# memo, and find the value of its ifnone. A String is pushed through each:
# @buf is the general Array that CRuby's push needs (infer-test checks the
# C).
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
    @other = [2.5]
    @n = 0
    @roots = []
    i = 0
    while i < m
      @roots << Node.new
      i += 1
    end
  end
  def snapshot_into(store) = store.add_draw(@roots)
  def show = p(@buf)
  def walk(node)
    pr = @buf
    v = node.value
    pr[0] = v
    0
  end
  def get_buf = @buf
  def foreign
    walk(@roots[0])
    x = get_buf
    t = 0.0
    y = x.each_with_index { |e, i| }
    y << "str"
    y = x.each_with_object(@buf) { |e, a| }
    y << "str"
    y = x.find(-> { @buf }) { |e| false }
    y << "str"
    p t
  end
end
f = Forest.new(2)
f.foreign
f.snapshot_into(Store.new)
f.show
