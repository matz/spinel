# The initialize of Data and of Struct taken as a Method: it sets the
# members of an allocated object, past an initialize that its class defines.
D = Data.define(:x, :y) { def initialize(x:, y: 3) = super(x: x * 2, y: y) }
Plain = Data.define(:q)
S = Struct.new(:a, :b) { def initialize(a) = super(a, 9) }

init = Data.instance_method(:initialize)
d = D.allocate
p init.bind_call(d, x: 1, y: 2), d, d.frozen?
q = Plain.allocate
init.bind(q).call(q: "v")
p q
begin
  init.bind_call(Plain.allocate, z: 1)
rescue ArgumentError => e
  puts e.message
end
s = S.allocate
Struct.instance_method(:initialize).bind_call(s, 1, 2)
p s, S.new(1)
own = D.allocate
D.instance_method(:initialize).bind_call(own, x: 5)
p own

# a second initialize of a Struct sets each member
Pair = Struct.new(:a, :b)
pair = Pair.new(1, 2)
Pair.superclass.instance_method(:initialize).bind_call(pair, 3)
p pair
Twice = Struct.new(:a, :b) { def initialize(*) = (super(1, 2); super(5)) }
p Twice.new
KeyPair = Struct.new(:a, :b, keyword_init: true)
pair = KeyPair.new(a: 1, b: 2)
KeyPair.superclass.instance_method(:initialize).bind_call(pair, a: 3)
p pair, KeyPair.new, KeyPair.new(b: 1)
