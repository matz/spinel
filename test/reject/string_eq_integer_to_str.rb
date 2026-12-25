# spinel: reject-subclass: comparing a String with a value of class Integer, for which the program defines to_str, is not supported
class Integer
  def to_str = "5"
end
p "5" == 5
