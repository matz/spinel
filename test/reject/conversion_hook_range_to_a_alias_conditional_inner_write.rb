# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# M's own N is written only when the condition holds: else `N::R = Range` in M writes the top level's N::R.
module K; end
module N; end
module M
  N = ::K if ARGV.size > 5
  N::R = Range
end
Q = N::R
class Q; def to_a = [:own]; end
p [*(1..3)]
