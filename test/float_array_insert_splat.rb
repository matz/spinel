a = [1.5, 2.5]
b = a.dup
p a.insert(1, *b)
p a.insert(-2, *a)
p b

values = [nil, 4.5]
c = [0.5, 1.5]
p c.insert(1, *values)
p c[1]
p c.insert(6, *b)
p c.insert(0, *b.first(0))

frozen = [1.5].freeze
begin
  frozen.insert(0, *b)
rescue FrozenError => e
  p e.class
end
