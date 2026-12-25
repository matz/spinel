# spinel: reject-subclass: comparing a String with a value of class TrueClass, for which the program defines to_str, is not supported
class TrueClass
  def to_str = "true"
  def ==(o) = o == "true"
end
x = [true, 1][ARGV.size]
p "true" == x
