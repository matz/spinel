# The memo is the result of with_object. The block result still goes back
# to the method that made the Enumerator, even in statement position.
s = +"aaa"
e = s.gsub!(/a/)
e.with_object([]) { |m, obj| "x" }
p s

s = +"aaa"
memo = []
r = (0; s.gsub!("a")).each_with_object(memo) { |m, obj| obj << m; "y" }
p r.equal?(memo), memo, s

a = [1, 2, 3]
items = a.map!
items.with_object([]) { |x, obj| x * 10 }
p a
a.select!.each_with_object([]) { |x, obj| x > 10 }
p a

s = +"aa"
g = s.gsub!(/a/)
begin
  g.with_object([]) { |m, obj| s.clear; "x" }
rescue RuntimeError => err
  p err.message
end

# A boxed each_with_object Enumerator yields a pair as one item.
pairs = [1, 2].each_with_object(:seed)
p [pairs, 1][0].with_object([]) { |x, o| o << x }
g = Enumerator.new { |y| y.yield(1, 2); y.yield(3, 4) }
p [g, 1][0].with_object([]) { |x, o| o << x }
