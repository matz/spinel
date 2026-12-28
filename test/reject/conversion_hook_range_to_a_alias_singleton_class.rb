# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A rooted write in `class << self` (`::R = Range`) writes the top level's R, so `class R` reopens Range.
class << self; ::R = Range; end
class R; def to_a = [:own]; end
p [*(1..3)]
