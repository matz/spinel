# A blockless take_while or drop_while reads its Hash or Range when it is
# walked, not when it is made.
h = {a: 1}
e = h.drop_while
h[:b] = 2
p e.with_index { |x, i| i < 1 }
p e, e.size
h[:c] = 3
p e.each { false }, e.with_object([]) { |x, m| m << x; x[1] < 2 }
h.delete(:a)
p e.next

t = h.take_while
h[:b] = 20
p t.with_index { |x, i| i < 1 }, t.next
h.clear
p t.to_a

r = 0
200.times { r += (1..1_000_000).take_while.next + (5...1_000_000).drop_while.next }
p r
p (1..5).drop_while.with_index { |x, i| i < 3 }, (1...4).take_while.with_index { true }
p (3..1).take_while.with_index { true }, (1..3).take_while
begin
  (3..1).drop_while.next
rescue StopIteration => err
  p err.message
end
