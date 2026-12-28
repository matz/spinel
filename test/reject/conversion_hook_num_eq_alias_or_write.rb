# spinel: reject-subclass: comparing a number with a value of class Symbol, for which the program defines ==, is not supported
# `R ||= Integer` does not write R, which holds Float: `class R` reopens Float, and Integer's == asks the Symbol's.
R = Float
R ||= Integer
class R
  def ==(o) = :own
end
class Symbol
  def ==(o) = true
end
p(1 == :a)
