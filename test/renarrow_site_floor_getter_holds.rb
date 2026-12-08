# A site floor whose Array a getter hands to a local (`x = get_buf`, `def
# get_buf = @buf`) through which a String is pushed stays general: the
# getter's call binds the local to @buf, so the push reaches the site's
# Array, and @buf is the general Array that CRuby's push needs.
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
  def show = p(@buf)

  def backfit(use)
    walk(@roots[0])
    x = get_buf
    x << "str" if use
    x.size
  end

  def get_buf = @buf

  def walk(node)
    pr = @buf
    v = node.value
    pr[0] = v
    0
  end
end

f = Forest.new(2)
p f.backfit(true)
f.snapshot_into(Store.new)
f.show
