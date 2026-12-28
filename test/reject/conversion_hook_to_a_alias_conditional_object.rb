# spinel: reject-subclass: an implicit conversion of a value of class Integer through Object#to_a, which the program redefines, is not supported
# A class header whose constant alias may hold Range or Object (`R = Object if c` after `R = Range`): the reopening may be Object's, so the splat of an Integer is refused.
R = Range
$VERBOSE = nil
R = Object if ARGV.empty?
class R; def to_a = [:own]; end
p [*1]
