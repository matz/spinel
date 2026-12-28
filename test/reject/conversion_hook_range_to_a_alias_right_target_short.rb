# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# With fewer elements than targets, the right targets take the elements left after the left ones, in order:
# `a, *r, R, S = 0, Range` binds R to Range and S to nil.
a, *r, R, S = 0, Range
Q = R
class Q; def to_a = [:own]; end
p [*(1..3)]
