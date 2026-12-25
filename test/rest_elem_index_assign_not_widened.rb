def m(*r) = r[0][0] = "s"
m(["x"])
a = [1]
m(a)
p a
pr = proc { |*r| r[0][0] = "s" }
pr.call(["x"])
f = [1]
pr.call(f)
p f
