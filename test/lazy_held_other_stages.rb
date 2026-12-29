# The other stages of a held Lazy, with the values of one yield together and apart.
class Many
  include Enumerable
  def each
    yield 1, 2
    yield 3
    yield
    yield [4, 5]
    self
  end
end
def id(l) = l
m = id(Many.new.lazy)
p id(m.filter_map { |*a| a }).to_a, id(m.flat_map { |*a| [a] }).to_a
p id(m.take_while { |*a| a != [nil] }).to_a, id(m.drop_while { |*a| a[0] != 3 }).to_a
p id(m.uniq { |*a| a.size }).to_a, id(m.compact).map { |*a| a }.to_a, id(m.drop(1)).map { |*a| a }.to_a
l = id([1, nil, 2, 2, 3].lazy)
p l.drop(2), l.drop(2).size, l.drop(9).size, l.drop(1).to_a, l.compact, l.uniq.to_a, l.compact.to_a
p l.uniq.size, l.filter_map { |x| x && x + 1 }.to_a, l.flat_map { |x| x == 2 ? x : [x, [x]] }.to_a
p id([1, 2].lazy).flat_map { |x| [x].lazy.map { |y| y + 1 } }.to_a
begin
  l.drop(-1)
rescue ArgumentError => e
  puts e.message
end
begin
  l.filter_map
rescue ArgumentError => e
  puts e.message
end
n = 0
r = id((1..).lazy).take_while { |x| n += 1; x < 3 }
p r.to_a, n, id((1..).lazy).uniq { |x| x % 3 }.first(3)
p l.each_with_object([]), l.each_with_object([]).first(1), l.with_object("a")
p l.each_with_object([]) { |x, a| a << x }
u = l.uniq
p u.to_a, u.to_a
l = id([1, 2, 4, 9, 10].lazy)
p l.zip([1, 2]).to_a, l.zip([1, 2], [3]).first(1), l.zip([1]).size
p l.chunk_while { |a, b| b == a + 1 }.to_a, l.slice_when { |a, b| b != a + 1 }.first(1)
p id([].lazy).chunk_while { |a, b| true }.to_a
z = [1, 2].lazy.zip([3, 4])
p z.to_a
c = [1, 2, 4].lazy.chunk_while { |a, b| b == a + 1 }
p c.to_a
p (1..).lazy.with_index { |x, i| p [x, i] }.first(2)
p (1..).lazy.with_index(5).map { |x, i| x * i }.first(2)
p({ a: 1, b: 2 }.lazy.with_index { |kv, i| p kv, i }.to_a)
def w(e) = e.lazy.with_index(1) { |x, i| p i }.map { |x| x }.first
p w([4, 5]), w(7..), w([8].each)
