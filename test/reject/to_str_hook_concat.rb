# spinel: reject-subclass: an implicit conversion of a value of class Symbol through Symbol#to_str, which the program redefines, is not supported
# Symbol#to_str redefined in a reopening is not what the builtin's
# conversion of the argument to a String calls (CRuby calls it): refused
# at the argument.
class Symbol
  def to_str = "I5"
end
x = :sy
s = +"a"; s.concat(x); p s
