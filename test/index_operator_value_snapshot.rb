a = [1]
p((a[0] += 1) + (a[0] += 2))
p a
h = {a: 1}
p((h[:a] += 1) == (h[:a] += 2))
p h
strings = ["x"]
p((strings[0] += "y") + (strings[0] += "z"))
p strings

def seen(x)
  p x
  x
end

a = [10]
p((seen(a)[seen(0)] += seen(1)) + (a[0] += 2))
p a
