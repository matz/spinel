h = {[0] => 0}
60.times { |i| h[[i]] = i }
d = h.dup
d.update(h) { |_, old, value| h.delete([value + 1]); old + value }
p h.size, d[[58]], d[[59]]
s = {[0] => 0}
60.times { |i| s[[i]] = i }
walk = s.transform_values!
walk.each { |v| s.delete([v + 1]); v * 2 }
p s.size, s[[58]], s[[59]]
