# A Struct's own initialize hands super a new Array a builtin answers
# (`x.bytes`). Where the class escapes as a value, an element read of a
# boxed value (`x[0]`) may be the class's `[]`, which binds initialize's
# parameter: the receiver of `bytes` is then of more than one kind, and a
# store of another kind into the member still widens it.

def y1(a) = yield(a)
def call1(a, &b) = b.call(a)
a = [+"s"]; call1(a) { |x| x << 8; p x[0].upcase }; p a

S = Struct.new(:v) do
  def initialize(x) = super(x.bytes)
end
s = S.new(+"ab"); y1(s.v) { |x| x << +"s" }; p s.v
$keep = S
