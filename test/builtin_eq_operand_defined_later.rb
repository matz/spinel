# A compare that runs ahead of the operand's own == or to_str, or in a
# program whose own String#== is what runs, does not ask the operand.
p ["a"].include?(:x)
class String
  def ==(o) = true
end
class Symbol
  def to_str = to_s
  def ==(o) = false
end
p("a" == :x, "a" != :x)
