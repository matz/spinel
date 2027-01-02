# a curried lambda answers what each `return` and its last statement do
g = ->(x, y) { return y if y; 0 }
p g.curry[1]["s"], g.curry[1][1.5], g.curry[1, [2]], g.curry.(1).(nil), g.to_proc.curry[1][{ a: 1 }]
p %w[a b].map(&g.curry[1])
h = ->(x, y) { [1].each { return [x, y] }; 0 }
p h.curry[:k]["v"]

def pick(x, y) = (return y if y; 5)
p method(:pick).curry[1]["s"], method(:pick).curry[1][nil]

# nil in place of an Integer
p ->(x, y) { return if y; 5 }.curry[1][2]
p ->(x, y) { 5 if x == y }.curry[1][2]
p ->(x, y) { [1, 2].index(x + y) }.curry[1][2]
p proc { |x, y| next if y; 5 }.curry[1][2]
p ->(x, y) { x.size + y.size; 4 }.curry["a"]["b"] + 1

# composed with a lambda, either way
w = ->(a) { [a] }
i = ->(a) { a }
j = ->(x, y) { return y }
p (w << j.curry[1]).call("s"), (j.curry[1] >> w).call(1.5), (i >> j.curry[1]).call([2]), (j.curry[1] << i).call(:q)
p (g.curry[1] >> j.curry[1]).call("t")

# nil from a builtin that answers an Integer
p ->(x, y) { "ab".index(y) }.curry[1]["z"], ->(x, y) { x == 1 ? ("ab" <=> y) : 3 }.curry[1][2]
p ->(x, y) { return "ab".getbyte(y) if x; 3 }.curry[1][6], ->(x, y) { return (return "ab".rindex(y); 3); 4 }.curry[1]["z"]
