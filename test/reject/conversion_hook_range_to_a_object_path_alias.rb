# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A class header that may reopen Range through a constant alias (object_path_alias) redefines Range#to_a, so the splat is refused.
module M
  class Range; end
  A = Object::Range
end
class M::A; def to_a = [:x]; end
p [*(1..3)]
