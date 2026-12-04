# Hash#reverse_each through a rest's splat (`t.reverse_each(*a, &b)`): the
# arm walks the Hash through its pair Array and answers the Hash, as a
# call written directly does, where it answered the pair Array.

def k(t, *a, &b) = t.reverse_each(*a, &b)
k({a: 1, b: 2}) { |kk, v| p [kk, v] }
p k({a: 1, b: 2}).to_a
p k({a: 1, b: 2}).class
p(k({a: 1}) { |x| x })
r = k({x: 9}) { |kk, v| v }
p r
