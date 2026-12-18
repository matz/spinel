# String#== with an operand that has a to_str: the == of the operand
# answers, and to_str is not called.

class Name
  attr_accessor :name
  def initialize(n) = @name = n
  def ==(other) = (puts "== #{other.inspect}"; name == other)
  def to_str = (puts "to_str"; name.to_str)
end
m = Name.new("Anon")
p "Anon" == m, "Other" == m, m == "Anon", "Anon" != m
p "Anon".eql?(m), "Anon".equal?(m), ["Anon"] == [m], ["Anon"].include?(m)
p "x" + m

# no ==: the default of Object answers
class Plain
  def to_str = "p"
end
q = Plain.new
p "p" == q, q == "p", "p" + q

# no to_str
class Bare; end
p "p" == Bare.new
