# Regression test for GC rooting when an operand is a multi-statement
# parenthesized expression `(f; x)` whose leading statement allocates.

p 1.step(by: 3).first(([nil]; 3))
p 1.step(by: 3).first(([]; 3))
p 1.step(by: 3).first(({}; 3))
p "abc".each_char.first(([nil]; 2))
p(/(.)(.)/.match("ab")[([nil]; 1)])
i = 1
p((2**70 + i) * ([nil]; 3))

def mk = { "a" => 1 }
p mk[(Object.new; "a")]
p mk.key?((Object.new; "a"))

s = "b"
p(i.to_s <= (Object.new; s))

k = :a
p((Object.new; k.to_s) * (Object.new; 3))

n = [1, 2, 3]
p((Object.new; n & [2, 3]) & (Object.new; [2]))

class Q
  def initialize(a, b)
    @a = a
    @b = b
  end
  attr_reader :a, :b
end
qs = [(Object.new; Q.new(0, (Object.new; "x"))), Q.new(0, "y")]
p [qs.size, qs[0].b, qs[1].b]
