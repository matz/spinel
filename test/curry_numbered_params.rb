# curry waits for every numbered parameter of a lambda or a proc
add = -> { _1 + _2 }
c = add.curry
p c[1][2], c.(1).(2), c[1, 2]
g = c[10]
p g[1], g[2]
p [1, 2].map(&g)
p lambda { _1 + _2 + _3 }.curry[1, 2][3]
p proc { _1 + _2 }.curry[1][2]
p(-> { [_1, _2] }.curry["a"][nil])
p(-> { _2 }.curry[1][2])
p(-> { _1 + 1 }.curry[1])
p(-> { it + 1 }.curry[1])
REPEAT = -> { _1 * _2 }
p REPEAT.curry["ab"][2]
p proc { _1 + _2 }.curry(2)[3][4]
