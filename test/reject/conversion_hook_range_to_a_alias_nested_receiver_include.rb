# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `N.include(Inc)` in a nested module changes N's ancestors: Inc::M may be the M that `M::R = Own` writes.
class Own; end
module Inc; module M; end; end
module M; R = Range; end
module N
  module Inner; N.include(Inc); end
  M::R = Own
end
class M::R; def to_a = [:own]; end
p [*(1..3)]
