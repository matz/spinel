def box(x) = [x, "s"].first
y = box([10, 20, 30, 40, 50])
p y.values_at(1.5..3.2)
b = box(1.5..3.2)
p y.values_at(b)
