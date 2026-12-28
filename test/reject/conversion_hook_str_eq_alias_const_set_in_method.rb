# spinel: reject-subclass: comparing a String with a value of class Float, for which the program defines to_str, is not supported
# A const_set in a called method may bind R again: the alias def does not hide Object's public to_str.
$VERBOSE = nil
class Object
  def to_str = "o"
end
class Float
  def ==(o) = :feq
end
R = Float
def rebind = Object.const_set(:R, Integer)
rebind
class R
  private def to_str = "r"
end
p("x" == 1.5)
