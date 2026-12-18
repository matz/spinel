h = {1 => 2}
a = [{1 => 3}]
b = [{1 => 4}]
pr = proc { |_, old, value| old + value }
p h.update(*a, *b, &(puts "p"; pr))
p h.merge(*a, {1 => 5}, *b, &(puts "merge"; pr))
p h.merge!(*a, *b) { |_, old, value| old + value }
p h
