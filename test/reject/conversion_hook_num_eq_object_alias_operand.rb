# spinel: reject-subclass: comparing a number with a value of class TrueClass, for which the program defines ==, is not supported
# An Object#== through an alias: true has no == of its own, so Object's runs, and the compare stays refused.
O = Object
class O
  def ==(o) = true
end
p 1 == true
