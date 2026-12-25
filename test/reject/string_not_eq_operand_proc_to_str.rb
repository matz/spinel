# spinel: reject-subclass: comparing a String with a value of class Proc, for which the program defines to_str, is not supported
# ... and so does String#!=.
class Proc
  def to_str = "a"
  def ==(o) = true
end
pr = proc { 1 }
p "a" != pr
