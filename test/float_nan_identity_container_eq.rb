# A NaN held by value: the same NaN met twice is one value (Array#==,
# Array#eql?, Hash#== find it as include? does), while Float's own
# ==, === and <=> keep a NaN unequal to every NaN.
x = 0.0 / 0.0
fa = [1.5, x]
ma = [1, x]
p [x] == [x], fa == [1.5, x], ma == [1, x]
p [x].eql?([x]), fa.eql?([1.5, x]), ma.eql?([1, x])
p({ a: x } == { a: x }, { 1 => x } == { 1 => x })
p [[x]] == [[x]], [fa] == [[1.5, x]]
p x == x, x === x, (x <=> x).inspect
p fa.include?(x), ma.include?(x), fa.index(x), ma.index(x)
p [1.5, 2.5] == [1.5, 2.5], [1.5] == [2.5], [1, 2.5] == [1, 2.5]
p({ a: x } == { a: x }, { 1 => x } == { 1 => x }, { "s" => x } == { "s" => x })
p({ a: x }.eql?({ a: x }), { "s" => [x] } == { "s" => [x] })
