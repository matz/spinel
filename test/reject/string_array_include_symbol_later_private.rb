# spinel: reject-subclass: comparing a String with a value of class Symbol, for which the program defines to_str, is not supported
# to_str is public where the search runs, and String#== asks a private ==.
class Symbol
  def to_str = "a"
  private def ==(o) = true
end
p ["a"].include?(:x)
class Symbol
  private :to_str
end
