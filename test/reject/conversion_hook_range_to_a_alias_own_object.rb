# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `Object::Range` inside M reads M's own Object, whose Range is the builtin.
module M
  module Object
    Range = ::Range
  end
  A = Object::Range
end
class M::A
  def to_a = [:own]
end
p [*(1..2)]
