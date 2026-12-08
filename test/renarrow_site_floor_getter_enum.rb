# A site floor the re-narrow resets where its Array goes into a local
# through a getter on self (`x = get_buf`) and the local is the receiver of
# an Enumerable method written in Ruby (find, count and any? with a block,
# each_with_index, each_with_object, filter_map, grep with a block,
# group_by, partition, min_by, max_by). The call runs the method's copy,
# whose receiver parameter was picked while the local was the general
# Array: a box the binding graph does not follow, so the floor stayed
# general. It is judged by the builtin's rows instead. @buf stays
# Array[Float] (infer-test checks the C).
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
    p x.find { |e| e > -1.0 }
    p x.count { |e| e > -1.0 }
    p x.any? { |e| e > 1.0 }
    x.each_with_index { |e, i| t += e * i }
    p(x.each_with_object([]) { |e, a| a << e }.size)
    p x.filter_map { |e| e * 2.0 if e > -1.0 }
    p x.grep(Float) { |e| e + 1.0 }
    p x.group_by { |e| e > 1.0 }.size
    p x.partition { |e| e > 1.0 }.size
    p x.min_by { |e| -e }
    p x.max_by { |e| -e }
    p t
  end
end
f = Forest.new(2)
f.foreign
f.snapshot_into(Store.new)
f.show
