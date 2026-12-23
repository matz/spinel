a = [+"a", 1]
r = a.permutation(2).each { |x, y| x << "!" if x.is_a?(String) }
p a, r.equal?(a)
b = [+"b", 1]
b.permutation(2).each { |x, y| x << "!" if x.is_a?(String) }
p b
c = [+"c", 1]
c.permutation(2) { |x, y| x << "!" if x.is_a?(String) }
p c
