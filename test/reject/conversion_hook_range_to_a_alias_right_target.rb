# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A right target after a rest takes the last element: `*a, R = 0, Range` binds R to Range.
class Own; end
$VERBOSE = nil
R = Own
*rest, R = 0, Range
class R; def to_a = [:own]; end
p [*(1..3)]
