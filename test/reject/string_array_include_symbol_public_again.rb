# spinel: reject-subclass: comparing a String with a value of class Symbol, for which the program defines to_str, is not supported
# The def is private, but to_str is public where the search runs.
class Symbol
  private def to_str = "a"
  public :to_str
  def ==(o) = true
end
p ["a"].include?(:x)
