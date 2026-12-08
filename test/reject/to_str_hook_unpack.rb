# spinel: reject-subclass: an implicit conversion of a value of class Integer through Integer#to_str, which the program redefines, is not supported
# Integer#to_str redefined in a reopening is not what the builtin's
# conversion of the argument to a String calls (CRuby calls it): refused
# at the argument.
class Integer
  def to_str = "I5"
end
x = 5
p "ab".unpack(x) rescue p $!.class
