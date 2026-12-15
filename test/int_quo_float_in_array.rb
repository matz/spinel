# Integer#quo of a Float a method answers, as an Array element: a Float.
# (Under --int-overflow=promote the generated C did not compile.)
def nz = -0.0
def half = 0.5
a = [3.quo(2), 1]
p a
b = [7.quo(nz), 1.5]
p b
c = [4.quo(half)]
p c
h = { k: 9.quo(half) }
p h
p [1.quo(half), 2.quo(4)]
