# NoMethodError#args of an index call a boxed value has no method for.
class P; end
def t; yield; rescue NoMethodError => e; p e.name, e.args, e.receiver.class; end
L = [P.new, 5, 1.5, nil, 1..2]
i = 0
a = "a" + i.to_s
[P.new].each { |x| t { p x[0, 1] } }
L.each { |x| t { x[0, 1] = "z" } }
L.each { |x| t { x[i, a.size] = a + "z" } }
L.each { |x| t { x["k", nil] = [a, 1] } }
