# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A class header that may reopen Range through a constant alias (alias_const_set) redefines Range#to_a, so the splat is refused.
Object.const_set(:R, Range)
class R; def to_a = [:x]; end
p [*(1..3)]
