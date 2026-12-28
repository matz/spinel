# spinel: reject-subclass: comparing a number with a value of class Symbol, for which the program defines ==, is not supported
# `class R` reopens Float or Integer, whichever R holds when it runs: Integer's == may stay the builtin, which asks
# the Symbol's own ==, so the compare stays refused.
$VERBOSE = nil
R = Integer
R = Float if ARGV.size == 0
class R
  def ==(o) = :own
end
class Symbol
  def ==(o) = true
end
p(1 == :a)
