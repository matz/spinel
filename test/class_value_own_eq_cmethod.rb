# A class's own class method `==` answers a class value comparison, including
# when both operands are class values; a class without one keeps identity.
class Outcome
  def self.==(o); true; end
end
class Never
  def self.==(o); false; end
end
class Plain; end
class Child < Outcome; end

p Outcome == String
p Outcome == "x"
p Outcome == Outcome
x = Outcome
y = String
p x == y
def cmp_eq(a, b) = a == b
def cmp_ne(a, b) = a != b
p cmp_eq(Outcome, String)
p cmp_eq(Plain, String)
p cmp_ne(Outcome, String)
p cmp_ne(Outcome, "x")
p Outcome != String
p Outcome != "x"
p Outcome.equal?(Outcome)
p Outcome.equal?("x")
p Plain == String
p Plain == Plain
p Plain != String
p String == Plain
p Never == String
p Never == Outcome
p Child == String
p Child != "x"
[Outcome, Never, Plain, Child].each do |k|
  p [k == String, k == "x", k != String, k != "x"]
end
