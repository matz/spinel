# An Enumerator of `yield 1, 2`, made by an object read from an Array that
# holds a class with `extend Enumerable` too: a method that takes one item
# of each step takes the two values as one Array.
class Cur
  extend Enumerable
end
class Mem
  def e
    return to_enum(:e) unless block_given?
    yield 1, 2
    yield 3
    yield
  end
end
s = [Mem.new, Cur].first
p s.e.with_object([]) { |a, h| h << a }
p s.e.each_with_object([]) { |a, h| h << a }
p s.e.each_with_object([]) { |(a, b), h| h << a << b }
p s.e.inject([]) { |h, a| h << a }
p s.e.reduce { |a, b| [a, b] }
p s.e.map { |a| a }, s.e.map { |a, b| [b, a] }, s.e.to_a
p s.e.with_index(1).map { |a, i| [a, i] }
p s.e.select { |a| a }, s.e.group_by { |a| a.class }, s.e.each_slice(2).to_a
