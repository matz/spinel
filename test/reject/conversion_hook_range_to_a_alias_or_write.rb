# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A class header that may reopen Range through a constant alias (alias_or_write) redefines Range#to_a, so the splat is refused.
R ||= Range
class R; def to_a = [:x]; end
p [*(1..3)]
