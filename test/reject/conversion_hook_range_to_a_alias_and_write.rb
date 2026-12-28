# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `R &&= Range` runs, since R holds a class: `class R` reopens Range.
class Own; end
$VERBOSE=nil
R = Own
R &&= Range
class R; def to_a = [:own]; end
p [*(1..3)]
