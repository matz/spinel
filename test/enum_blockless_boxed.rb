require "set"

class Bag
  include Enumerable
  def initialize(a) = @a = a
  def each(&b)
    return to_enum(:each) { @a.size } unless b
    @a.each(&b)
    self
  end
end

class Sized < Bag
  def size = 3
end

def t(label)
  p [label, yield]
rescue => e
  p [label, e.class, e.message]
end

typed = Bag.new([1, 2, 3])
boxed = [Bag.new([1, 2, 3]), 1][0]
sized = [Sized.new([1, 2, 3]), 1][0]
[[:typed, typed], [:boxed, boxed], [:sized, sized]].each do |l, o|
  t([l, :select]) { o.select.size }
  t([l, :sort_by]) { o.sort_by.size }
  t([l, :map]) { o.map.size }
  t([l, :ewi]) { o.each_with_index.size } unless l == :sized
  t([l, :ewi_each]) { o.each_with_index.each { |x, i| i }.equal?(o) }
end

S = Struct.new(:a, :b)
st = [S.new(1, 2), 1][0]
se = [Set[1, 2], 1][0]
t(:st_ewi) { st.each_with_index.class }
t(:st_ewi_a) { st.each_with_index.to_a }
t(:st_ewi_size) { st.each_with_index.size }
t(:se_ewi) { se.each_with_index.class }
t(:se_ewi_a) { se.each_with_index.to_a }
t(:se_map) { se.map.class }
t(:se_map_size) { se.map.size }
t(:se_map_with_index) { se.map.with_index { |x, i| x * i } }
t(:se_sel) { se.select.size }
t(:se_map_block) { se.map { |x| x + 1 } }
