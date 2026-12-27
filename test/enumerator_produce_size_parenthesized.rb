# Enumerator.produce with a parenthesized size: (statements that run
# first, then the size) lowers as the literal size does.
e8 = Enumerator.produce(size: ("a".dup; 3)) { 42 }
e10 = Enumerator.produce(nil) { |x| x.nil? ? 1 : x + 1 }
p e10.take(4)
p e8.size, e8.take(2)
puts "before"
e = Enumerator.produce(1, size: (puts "size"; nil)) { _1 * 2 }
p e.size, e.take(3)
