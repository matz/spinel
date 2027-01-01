# each_entry with a block on a blockless map, select or reject walks the elements and answers the Enumerator.
class T
  include Enumerable
  def each
    yield 1
    yield 2, 3
    self
  end
end
t = T.new
p t.map.each_entry { |x| p x }.class
p t.select.each_entry { |x| p x }.class
p t.reject.each_entry { |x, y| p [x, y] }.class
p t.collect.each_entry { |x| p x }.class
p t.filter.each_entry { |x| p x }.class
p t.flat_map.each_entry { |x| p x }.class
p t.filter_map.each_entry { |x| p x }.class

seen = []
e = [1, [2, 3], nil].map.each_entry { |x| seen << x }
p e.class, e.size, seen
p [1, 2].select.each_entry { |x| p x }.inspect
p [1, 2].reject.each_entry { |x| p x }.to_a
p (1..3).map.each_entry { |x| p x }.next
p({ a: 1, b: 2 }.map.each_entry { |x| p x }.class)
p({ a: 1 }.select.each_entry { |k, v| p [k, v] }.class)
p [5].map.each_entry { |x| break x * 2 }
p 3.times.map.each_entry { |x| p x }.class
def f(a) = a.map.each_entry { |x| return x if x > 1 }
p f([1, 2, 3])
p f(1..4)
[1, 2].map.each_entry { |x| p x }
[7, 8].map.each_entry(&:succ)

class S < Struct.new(:a)
  include Enumerable
  def each(&) = a.each(&)
end
xs = [S.new([1, 2]), [3, 4], { k: 5 }]
xs.each { |x| p x.map.each_entry { |y| p y }.class }
xs.each { |x| p x.select.each_entry { |y| p y }.class }
