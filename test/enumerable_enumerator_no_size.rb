# A blockless Enumerable method over an object with no size answers an Enumerator
# whose size is nil
def t(n) = puts("#{n}: #{yield.inspect}")
class Num
  include Enumerable
  def initialize(*l) = @l = l
  def each = @l.each { |x| yield x }
end
class Sz < Num
  def size = @l.size
end
z = Sz.new(1, 2, 3, 4, 5)
n = Num.new(1, 2, 3)
t(:ewi) { z.each_with_index.size }
t(:entry) { z.each_entry.size }
t(:map) { z.map.size }
t(:sel) { z.select.size }
t(:gb) { z.group_by.size }
t(:ewo) { z.each_with_object([]).size }
t(:rev) { z.reverse_each.size }
t(:toenum) { z.to_enum.size }
t(:find) { z.find.size }
t(:tw) { z.take_while.size }
t(:cyc) { z.cycle.size }
t(:cyc2) { z.cycle(2).size }
t(:n_cons) { n.each_cons(2).size }
t(:n_slice) { n.each_slice(2).size }
t(:n_map) { n.map.size }
t(:n_ewi) { n.each_with_index.size }
t(:n_entry) { n.each_entry.size }
t(:n_cyc) { n.cycle.size }
t(:n_gb) { n.group_by.size }
t(:n_ewo) { n.each_with_object([]).size }
t(:n_rev) { n.reverse_each.size }
t(:n_sel) { n.select.size }
t(:n_sortby) { n.sort_by.size }
t(:n_cyc2) { n.cycle(2).size }
t(:walk) { [n.each_entry.to_a, n.group_by.to_a, n.reverse_each.to_a, n.cycle.first(4), n.each_with_object(0).to_a] }
# (a Struct has one, its member count)
StS = Struct.new(:a, :b)
sts = StS.new(1, 2)
p [sts.each.size, sts.each_entry.size, sts.each_pair.size]
p [sts.map.size, sts.select.size, sts.group_by.size, sts.reverse_each.size, sts.cycle.size, sts.each_with_index.size, sts.each_with_object(1).size, sts.sort_by.size]
class StT < Struct.new(:x)
  include Enumerable
end
p [StT.new(1).each_entry.size, StT.new(1).map.size, StT.new(1).reverse_each.size]
p [StS.new(1, 2), StT.new(1)].map { |v| v.each.size }
class StU < Struct.new(:x)
  undef_method :size
end
p StU.new(1).each.size
p [StU.new(1).map.size, StU.new(1).each_entry.size]
StV = Struct.new(:a) { undef size }
p StV.new(1).each.size, StV.new(1).map.size, StV.new(1).each_entry.size
memo = [1, 2, 3].each
r = StV.new(1).each_with_object(memo) { |x, m| x }
p r.size, memo.size
