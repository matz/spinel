# A blockless take_while or drop_while is an Enumerator whose block's answers
# say where the walk stops, on an Array, a Hash or a Range, and through
# with_index, with_object and each.
a = [3, 1, 2]
h = { a: 1, b: 2 }
r = 1..3

p a.take_while.with_object([]) { |x, m| m << x }
p a.take_while.each_with_object([]) { |x, m| m << x }
p a.take_while.with_index { |x, i| i < 2 }
p a.drop_while.with_index(1) { |x, i| i < 2 }
p a.take_while.each { |x| x > 2 }

p h.take_while.with_index { |x, i| i < 1 }
p h.drop_while.with_index { |x, i| i < 1 }
p h.take_while.each { |k, v| v < 2 }
p h.drop_while.each { |k, v| v < 2 }
p h.take_while.each { |k, v| break k }
p h.take_while.with_index(1).to_a

p r.take_while.with_index { |x, i| i < 1 }
p r.drop_while.with_index { |x, i| i < 1 }
p r.drop_while.each { |x| x < 3 }
p r.take_while.with_object(:m) { |x, m| x < 3 }
p (1..).take_while.with_index { |x, i| i < 3 }
p (1..).take_while.each { |x| x < 4 }

p h.take_while, r.drop_while
p r.take_while.next, h.take_while.size

w = h.take_while
p w.each { |k, v| v < 2 }
