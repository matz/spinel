h = {[0] => 0}
60.times { |i| h[[i]] = i }
d = h.dup
d.update(h) { |_, old, value| h.delete([value + 1]); old + value }
p h.size, d[[58]], d[[59]]
