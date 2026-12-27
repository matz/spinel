# A String compare or search answers false, and builds, where String#== does
# not ask the operand's own ==: its to_str is private, or another class's.
class TrueClass
  def to_str = "a"
  def ==(o) = true
end
class Time
  def ==(o) = true
  private
  def to_str = "a"
end
class A < StandardError
  def to_str = "a"
end
class B < StandardError
  def ==(o) = true
end
class C < StandardError
  def ==(o) = true
  private def to_str = "a"
end
class Symbol
  def to_str = "a"
  def ==(o) = true
  private :to_str
end
def get(k)
  raise k
rescue => x
  x
end
p ["a"].count(false), ["a"].include?(false), "a" != false
p ["a"].count(Time.at(0)), "a" != Time.at(0)
p "a" == get(A), "a" == get(B), "a" == get(C), ["a"].include?(get(A)), ["a"].count(StandardError.new)
p ["a"].include?(:x), "a" != :x
