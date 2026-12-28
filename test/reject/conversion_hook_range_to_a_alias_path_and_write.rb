# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `M::R &&= Range` runs, since M::R holds a class: `class M::R` reopens Range.
class Own; end
module M; R = Own; end
M::R &&= Range
class M::R; def to_a = [:own]; end
p [*(1..3)]
