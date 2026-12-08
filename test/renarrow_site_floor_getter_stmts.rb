# A site floor the re-narrow resets where its Array goes into a local
# through a getter that does something else before it hands back its ivar
# (`def get_buf; @reads += 1; @buf; end`). Its every exit is @buf, so its
# call reads @buf as an attr_reader's does, the floor is reset, and @buf
# stays Array[Float] (infer-test checks the C).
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
    @reads = 0
    @roots = []
    i = 0
    while i < m
      @roots << Node.new
      i += 1
    end
  end

  def snapshot_into(store) = store.add_draw(@roots)

  def backfit
    walk(@roots[0])
    res_p = get_buf
    res_p.size + @reads
  end

  def get_buf
    @reads += 1
    @buf
  end

  def walk(node)
    pr = @buf
    v = node.value
    pr[0] = v
    0
  end
end

f = Forest.new(2)
p f.backfit
f.snapshot_into(Store.new)
