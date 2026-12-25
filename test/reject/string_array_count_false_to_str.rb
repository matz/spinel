# spinel: reject-subclass: comparing a String with a value of class FalseClass, for which the program defines to_str, is not supported
# A literal false is asked of FalseClass, not TrueClass.
class FalseClass
  def to_str = "a"
  def ==(o) = true
end
p ["a"].count(false)
