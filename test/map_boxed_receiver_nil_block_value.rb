# map over a Range or an Array read out of a mixed Array keeps the nil
# the block answers.
def f(k) = (v = 2 if k == 0; v)
def g(k) = (k.odd? ? k * 1.5 : nil)

p [(0..2), 1][0].map { |k| f(k) }
p [[0, 1, 2], :x][0].map { |k| f(k) }
p [(1..4), "s"][0].map { |k| g(k) }
p [(0...3), nil][0].map { |k| k == 1 ? nil : k * 10 }
p [(0..2), 1][0].map { |k| f(k + 1) }
p [(0..3), 1][0].map { |k| [nil, 7, nil, 9][k] }
p [(0..2), 1][0].map { |k| k + 1 }
