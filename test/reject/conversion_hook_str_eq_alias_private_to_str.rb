# spinel: reject-subclass: comparing a String with a value of class Integer, for which the program defines to_str, is not supported
# The private to_str goes to Float or Integer, whichever R holds: it may hide nothing, so an Integer keeps
# Object's public to_str, and String#== asks the Integer's own ==.
$VERBOSE = nil
class Object
  def to_str = "o"
end
class Integer
  def ==(o) = :int_eq
end
R = Integer
R = Float if ARGV.size == 0
class R
  private def to_str = "r"
end
p("1" == 1)
