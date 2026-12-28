# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `const_set(:R, Range)` as the module body's last statement still binds M::R to Range: `class M::R` reopens Range.
module M
  const_set(:R, Range)
end
class M::R; def to_a = [:own]; end
p [*(1..3)]
