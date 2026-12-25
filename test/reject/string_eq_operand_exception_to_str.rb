# spinel: reject-subclass: comparing a String with a value of class Exception, for which the program defines to_str, is not supported
# String#== asks an operand with a to_str for its own == (CRuby answers
# true here): the compare would answer false, so it is refused.
class My < StandardError
  def to_str = "a"
  def ==(o) = true
end
def get
  raise My
rescue => e
  e
end
p "a" == get
