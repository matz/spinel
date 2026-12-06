m = /(a)(b)?/.match("a")
boxed = [m, :other][0]
def selections(m, r)
  p m.values_at(r)
rescue RangeError => e
  p e.message
end
def boxed_range(r) = [r, :other][0]

p m.values_at(-2..4), m.values_at(boxed_range(-2..4))
p boxed.values_at(-2..4), boxed.values_at(boxed_range(-2..4))
p m.values_at(...2), boxed.values_at(boxed_range(1...))
p m.values_at(1...1), boxed.values_at(boxed_range(1...1))
p m.values_at(0...2.9), boxed.values_at(boxed_range(0...2.9))
selections(m, -4..2)
selections(boxed, boxed_range(-4..2))
