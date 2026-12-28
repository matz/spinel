# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `class ::R` at the top level reopens the top level's R, which is Range; M's own R does not count.
class Own; end
R = Range
module M
  R = Own
end
class ::R; def to_a = [:own]; end
p [*(1..3)]
