# spinel: reject-subclass: comparing a String with a value of class Integer, for which the program defines to_str, is not supported
# String#== asks an operand that responds to to_str for its own ==, and
# Integer#== asks the String back (CRuby does not end the compare):
# refused at the compare.
class Integer
  def to_str = "I5"
end
x = 5
p("I5" == x)
