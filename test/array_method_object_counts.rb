# A typed array's Method of [] / []= / push called with the counts Array's
# op takes answers as the op does, and any other count is its ArgumentError
ia = [10, 20, 30, 40]
g = ia.method(:[])
p g.call(1, 2), g.call(1..2)
ia.method(:[]=).call(0, 2, 9)
p ia
s = ia.method(:[]=)
s.call(1..2, 7)
p ia
s.call(0, 1, 5)
p ia
begin
  g.call(0, 1, 2)
rescue ArgumentError => e
  p e.message
end
begin
  s.call(0, 1, 2, 3)
rescue ArgumentError => e
  p e.message
end
begin
  ia.method(:[]).call
rescue ArgumentError => e
  p e.message
end
p ia.method(:[]).to_proc.call(0, 2)
sa = %w[a b c d]
p sa.method(:[]).call(1, 2)
ss = sa.method(:[]=)
ss.call(0, 2, "z")
p sa

# a Float, Symbol or Hash array's []= and push
fa = [1.5, 2.5, 3.5]
fa.method(:[]=).call(0, 0.5)
p fa
f = fa.method(:[]=)
f.call(1, 2, 9.5)
p fa
fa.method(:push).call(1.25, 2.75)
p fa
sy = %i[a b]
sy.method(:[]=).call(0, :z)
p sy
h = [{a: 1}]
h.method(:[]=).call(0, {b: 2})
p h
