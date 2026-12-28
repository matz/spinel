# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `class Object::Range` inside M opens M's own Object's Range, so the bare `Range` in `A = Range` is the builtin.
module M
  module Object; end
  class Object::Range; end
  A = Range
end
class M::A
  def to_a = [:own]
end
p [*(1..3)]
