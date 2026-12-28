# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# M's own Range is written only when the condition holds: else `R = Range` in M reads the top level's Range.
module M
  Range = Class.new if ARGV.size > 5
  R = Range
end
class M::R; def to_a = [:own]; end
p [*(1..3)]
