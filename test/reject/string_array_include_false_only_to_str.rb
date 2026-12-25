# spinel: reject-subclass: comparing a String with a value of class FalseClass, for which the program defines to_str, is not supported
# A Boolean known only at run time may be of either class.
class TrueClass
  def ==(o) = true
end
class FalseClass
  def to_str = "a"
  def ==(o) = true
end
b = ARGV.size > 5
p ["a"].include?(b)
