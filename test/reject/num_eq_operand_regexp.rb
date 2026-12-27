# spinel: reject-subclass: comparing a number with a value of class Regexp, for which the program defines ==, is not supported
# Integer#== asks an operand that is no number for its own == (CRuby
# answers true here): the compare would answer false, so it is refused.
class Regexp
  def ==(o) = true
end
p(1 == /a/)
