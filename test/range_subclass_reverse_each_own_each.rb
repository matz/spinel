# Range#reverse_each of a subclass is Enumerable's, over its own #each, unless it walks back from an Integer
class Own < Range
  def each
    yield 7
    yield 8
  end
end
r = Own.new("a", "c")
p r.reverse_each.to_a
p(r.reverse_each { |x| p x }.equal?(r))
p r.reverse_each.size, r.reverse_each
p Own.new(1, 3).reverse_each.to_a
p Own.new(1, 3).reverse_each.size
p Own.new(1.0, 2.0).reverse_each.to_a
e = r.reverse_each
p e.next, e.next
p r.reverse_each.with_index.to_a
Own.new(1, 3).reverse_each { |x| p x }
p r.reverse_each.map { |x| x + 1 }
p Own.new(nil, 3).reverse_each.first(2)
begin
  Own.new(1, nil).reverse_each { }
rescue TypeError => e
  p e.message
end
[r, [1, 2]].each { |o| o.reverse_each { |x| p x } }
class Sub < Own; end
p Sub.new("a", "b").reverse_each.to_a
p (1..3).reverse_each.to_a, ("a".."c").reverse_each.to_a
  def second = first(2).last
