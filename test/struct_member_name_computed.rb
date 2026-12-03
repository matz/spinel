P = Struct.new([:x, 1][0], :y)
p P.new(3, 4).to_a
p P.members
S = Struct.new(:x, [:y, 1][0], keyword_init: true)
p S.new(y: 5).to_h
n = [:z, :w].last
Q = Struct.new(:a, n)
q = Q.new(1, 2)
p q.w, q.to_h
R = Struct.new("ab".to_sym, (1 > 0 ? :cd : :ef))
r = R.new(7, 8)
r.cd = 9
p r
D = Data.define([:u, :v][1], :t)
p D.new(1, 2)
p Struct.new(:k, [nil, :j].compact.first).new(1, 2).j
# a String names a member too (Struct.new's first argument names the class)
T = Struct.new(:a, "b")
p T.new(1, 2).b
E = Data.define("x", ["y"][0])
p E.new(x: 1, y: 2), E.members
