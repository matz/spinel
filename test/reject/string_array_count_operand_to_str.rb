# spinel: reject-subclass: comparing a String with a value of class Time, for which the program defines to_str, is not supported
# A search of a String Array compares as String#== does, which asks an
# operand with a to_str for its own ==.
class Time
  def to_str = "a"
  def ==(o) = true
end
p ["a"].count(Time.at(0))
