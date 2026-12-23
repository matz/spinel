def pick(a, i) = a[i]
xs = [2..3, 1, 1.0..2.0]
f = (1.0..3.0)
p f.cover?(pick(xs, 0)), f.cover?(pick(xs, 2))
