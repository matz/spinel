# A blockless each_with_object's Enumerator over an Array reads the Array
# at each step, as CRuby's walk does: a block that appends to the Array or
# shortens it changes what is walked, typed or held in a boxed slot.
a = [1, 2, 3]
e = a.each_with_object([])
p e.each { |x, acc| a << 4 if x == 1; acc << x }
b = [1, 2, 3, 4]
f = b.each_with_object([])
p f.each { |x, acc| b.pop if x == 1; acc << x }
c = [1, 2, 3]
g = c.each_with_object([])
g = :sym if ARGV.size > 99
p g.each { |x, acc| c << 4 if x == 1; acc << x }
d = [1, 2, 3, 4]
h = d.each_with_object([])
h = :sym if ARGV.size > 99
p h.each { |x, acc| d.pop if x == 1; acc << x }
# what the Enumerator answers otherwise
s = [5, 6].each_with_object([])
p s
p s.size
p s.to_a
p s.next
p s.next
begin
  s.next
rescue StopIteration => ex
  p ex.result
end
p s.with_index.to_a
p s.map { |x, acc| x * 2 }
p s.each { |x, acc| acc << x }
p s
q = [1, 2].each_with_object({})
q = :sym if ARGV.size > 99
p q.each { |x, h| h[x] = x * x }
p q.each { |x| x }
