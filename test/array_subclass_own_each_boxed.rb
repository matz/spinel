# An Array (or Hash) subclass with its own #each, held by a variable of mixed
# types: a method Array defines itself walks the Array's elements, and one it
# has from Enumerable calls the class's each.
class A < Array
  def each
    return to_enum(:each) unless block_given?
    yield 9
  end
end
class B < A; end
class P < Array; end
class H < Hash
  def each
    yield 9
  end
end
class C
  include Enumerable
  def each
    yield 9
    yield 7
  end
end
def own(x)
  a = []
  x.cycle(2) { |v| a << v }
  [x.any? { |v| v == 9 }, x.all? { |v| v == 9 }, x.none? { |v| v == 9 }, x.one? { |v| v == 9 },
   x.find { |v| v != 0 }, x.detect { |v| v != 0 }, x.find_index { |v| v == 9 }, x.count { |v| v != 9 },
   x.minmax, x.take_while { |v| v != 0 }, x.drop_while { |v| v == 0 }, a]
end
def enumerable(x)
  a = []
  x.each_with_index { |v, i| a << [v, i] }
  x.each_slice(2) { |v| a << v }
  [x.inject { |m, v| m }, x.each_with_object([]) { |v, m| m << v }, x.group_by { |v| v }, x.partition { |v| v == 9 },
   x.each_entry.to_a, x.min_by { |v| v }, x.flat_map { |v| [v] }, x.minmax { |m, v| v <=> m }, a]
end
[A.new([5, 3]), B.new([6]), [1, 2], C.new, P.new([4, 6])].each do |x|
  puts x.class
  p own(x)
  p enumerable(x)
end
h = H.new
h[5] = 3
def any(x) = x.any? { |v| v == 9 }
p any(h), any({ 9 => 1 }), any(C.new), any([9])
