# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A class header that may reopen Range through a constant alias (alias_method_value): `R.itself` may give Range, so the later write keeps the alias, and the splat is refused.
R = Range
$VERBOSE = nil
R = R.itself
class R; def to_a = [:x]; end
p [*(1..3)]
