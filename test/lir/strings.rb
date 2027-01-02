# frozen_string_literal: true
# A frozen String literal as a value of the steps: its one object, bytes and
# all, in each arm, kept in a local over a call, and nil beside it.
class Node
  def initialize(v)
    @v = v
  end
end

def mk(v) = Node.new(v)
def name_of(n) = n > 1 ? "many" : "one"
def quote(n)
  return "a\"\\\n\0%d é\xff" if n == 0
  s = "x"
  s = name_of(n) if n > 5
  s
end
def held(n)
  s = "held"
  a = mk(n)
  mk(n + 1)
  a.nil? ? nil : s
end
def word(n)
  s = "zero"
  while n > 0
    s = n % 2 == 0 ? "even" : "odd"
    n -= 1
  end
  s
end
def maybe(n) = n > 0 ? "some" : nil
def left(a) = a || "right"

p name_of(1), name_of(2), quote(0), quote(1), quote(6)
p quote(0).bytesize, quote(0).valid_encoding?, quote(0).encoding
p held(1), word(0), word(5), maybe(1), maybe(0), left(nil), left("left")
p name_of(1).equal?(name_of(1)), name_of(2).frozen?, name_of(2).equal?("many")
begin
  quote(1) << "y"
rescue FrozenError => e
  p e.message
end
