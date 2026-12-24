a = [1, 2]
a.fill(0, 7, -1)
p a
b = [1, 2]
b.fill(7, -2) { |i| i }
p b
c = ["a", "b"]
c.fill("x", 5, -3)
p c
