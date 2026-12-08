# spinel: reject-subclass: an implicit conversion through to_str of a value whose class only the run time knows, where the program redefines Integer#to_str, is not supported
# Integer#to_str redefined in a reopening is not what the builtin's
# conversion of the argument to a String calls (CRuby calls it): refused
# at the argument.
class Integer
  def to_str = "I5"
end
x = 5
p ["a", x].join("-")
