# Enumerator::Lazy.new: a Lazy of the program's own, whose block says what each value of the source becomes.
class M
  include Enumerable
  def each
    yield 1, 2
    yield 3
    yield
    yield [4, 5]
  end
end
def t
  p yield
rescue ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
l = Enumerator::Lazy.new(1..3) { |y, v| y << v * 10 }
m = Enumerator::Lazy.new(M.new) { |y, *v| y.yield(*v) }
p l, l.to_a, l.size, l.first(2), l.map { _1 + 1 }, l.map { _1 + 1 }.to_a
p m.to_a, m.map { |a, b| [b, a] }.to_a, m.select { |a, b| a }.to_a, m.size
t { Enumerator::Lazy.new([1]) }
p Enumerator::Lazy.new([1], 5) { }.size, Enumerator::Lazy.new([1], -> { 7 }) { }.size, Enumerator::Lazy.new([1], 5) { }.map { }.size
p Enumerator::Lazy.new([1, 2]) { |y, v| y << v << v }.to_a
p Enumerator::Lazy.new([[1, 2]]) { |y, *v| y.yield(*v) }.to_a
p Enumerator::Lazy.new([[1, 2]]) { |y, a, b| y.yield(a, b) }.to_a
p Enumerator::Lazy.new({ a: 1 }) { |y, k, v| y.yield(k, v) }.to_a
p Enumerator::Lazy.new(1..) { |y, v| y << v if v.odd? }.first(3)
p Enumerator::Lazy.new([3, 4]) { |y, v| [v, 0].each(&y) }.to_a
p Enumerator::Lazy.new([3]) { |y, v| y.yield }.to_a
p l.lazy.equal?(l), l.is_a?(Enumerator), Enumerator::Lazy === l
p Enumerator::Lazy.new([[1, 2], 3].each_with_index) { |y, *v| y << v }.to_a
l.each { |x| p x }
