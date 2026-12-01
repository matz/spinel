# A Method bound to a String's in-place mutator, held boxed, frozen, as a
# parameter or ivar, or passed as a block, changes that String as CRuby's does.
s = [+"a", 1].first
s.method(:concat).call("b")
p s
begin
  "lit".method(:concat).call("x")
rescue FrozenError => e
  p e.class
end
def grow(str) = str.method(:<<).call("!")
w = +"hi"
grow(w)
p w
class Box
  def initialize = @s = +"i"
  def add(x) = @s.method(:concat).call(x)
  attr_reader :s
end
b = Box.new
b.add("v")
p b.s
s = +"ab"
%w[c d].each(&s.method(:<<))
p s
t = +"q"
[1].each { t.method(:concat).call("r") }
p t
