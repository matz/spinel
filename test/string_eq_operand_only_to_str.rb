# String#== and #=== ask whether the operand responds to to_str and never call it: the operand's own == answers.
class TrueClass
  def to_str = "true"
end
p "true" == true, "a" == true, "a" != false, "true" === true, ["true"].include?(true)
case true
when "true" then p 1
else p 2
end
class NilClass
  def to_str = "n"
end
x = [nil, "n"][0]
p "n" == nil, "n" == x, "n" === x
class Symbol
  def to_str = to_s
end
p "a" == :a, "a" === :a, ["a"].index(:a)
