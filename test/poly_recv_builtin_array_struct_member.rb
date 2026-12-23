# The new Array a builtin answers for a receiver of more than one kind,
# handed to a Struct's constructor and to a super of the Struct's own
# initialize: a store of another kind into the member widens it.

def y1(a) = yield(a)

S = Struct.new(:v)
x = ARGV.size > 5 ? 1 : +"ab"
s = S.new(x.bytes); y1(s.v) { |e| e << +"s" }; p s.v

T = Struct.new(:v) do
  def initialize(x) = super(x.bytes)
end
t = T.new(ARGV.size > 5 ? 1 : +"cd"); y1(t.v) { |e| e << +"t" }; p t.v
