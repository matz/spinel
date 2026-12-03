# spinel: gc-stress
# An operand written `(f; x)` beside another operand of the call: the
# other operand stays rooted while f allocates, and the value of `(f; x)`,
# put in a temp ahead of the statement, is rooted while the operands
# beside it (an Array literal's own Array, the next element) allocate.
def mk = { "a" => 1 }
p 1.step(by: 3).first(([nil]; 3))
p "abc".each_char.first(([nil]; 2))
p(/(.)(.)/.match("ab")[([nil]; 1)])
i = 1
p((2**70 + i) * ([nil]; 3))
p mk[(Object.new; "a")]
p mk.key?((Object.new; "a"))
s = "b"
p(i.to_s <= (Object.new; s))
k = :a
p((Object.new; k.to_s) * (Object.new; 2))
n = [1, 2, 3]
p((Object.new; n & [1, 2]) & [2])
class Q
  def initialize(a, b)
    @a = a
    @b = b
  end
  attr_reader :b
end
qs = [(Object.new; Q.new(0, (Object.new; "x"))), Q.new(0, "y")]
p qs.size
p qs.map(&:b)
hs = [(Object.new; { k: (Object.new; "v") }), { k: "w" }]
p hs
