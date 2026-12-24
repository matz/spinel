def f(*a) = a
def g(a, b, c, d) = [a, b, c, d]
m = /(a)(b)?(c)/.match("ac")
p f(*m)
p g(*m)
