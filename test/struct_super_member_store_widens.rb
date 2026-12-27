# A store of another kind into a Struct member its own initialize sets
# through super widens the Array super hands it, a literal one and one a
# builtin builds (where another class defines a method of the name too).
def y1(a) = yield(a)
def call1(a, &b) = b.call(a)
a = [+"s"]
call1(a) { |x| x << 8; p x[0].upcase }

S = Struct.new(:v) do
  def initialize(x) = super(x.bytes)
end
s = S.new(+"ab")
y1(s.v) { |x| x << +"s" }
p s.v
$keep = S

T = Struct.new(:v) do
  def initialize = super([97, 98])
end
t = T.new
t.v << +"t"
p t.v

class Other
  def bytes
  end
end
