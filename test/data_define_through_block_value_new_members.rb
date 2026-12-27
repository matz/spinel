# A Data or Struct class made through a value a block hands back, held by
# a constant: its new types the members by its arguments, which a with of
# another kind then joins.
def y(v) = yield(v)
B = y(Data) { |v| v }.define(:x, :y)
b = B.new(x: 1, y: 2)
p b.with("x" => "s")
p b.x + 1
c = B.new(3, [4])
p c.with(y: :z), c.y
S = y(Struct) { |v| v }.new(:a, :b)
s = S.new(1, "t")
s.a = 2.5
p s, s.b
