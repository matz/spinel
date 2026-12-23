# `def Hash.m` gives the class Hash a method and reopens nothing: Hash's own
# instance methods stay the builtin's, so size and length are one method.
def Hash.build(n) = n

h = {}
p h.method(:size) == h.method(:length)
p Hash.build(3)
