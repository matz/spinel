# Data's new and [] hand their positionals to the class's own initialize as
# keywords named by the members, on every receiver that names one class:
# a bare new and self.new in a class method, self.class.new, a local, an
# inline Data.define, and a class under the Data class.
P = Data.define(:a) do
  def initialize(a:) = super(a: a + 1)
  def self.make(v) = new(v)
  def self.make2(v) = self.new(v)
  def again = self.class.new(a)
end

class R < P
  def initialize(a:) = super(a: a * 10)
end

p P.make(1)
p R.make(1)
p R.make2(2)
p P.new(5).again
p R.new(5).again

k = P
p k.new(1)
p k[2]

r = R
p r.new(3)
p r[3]
p R[4]
p R.new(a: 5)

blk = -> { j = R; j.new(6) }
p blk.call
[1].each { j = P; p j.new(7) }

def build
  k = P
  k.new(8)
end
p build

p Data.define(:z) { def initialize(z:) = super(z: z * 3) }.new(2)

S = Data.define(:a, :b) do
  def initialize(a:, b: 0) = super(a: a, b: b + 1)
  def self.pair(x, y) = new(x, y)
  def self.one(x) = new(x)
  def self.three(x, y, z) = new(x, y, z)
end
p S.pair(1, 2)
p S.one(4)

class T < Struct.new(:a, :b)
  def sum = a + b
end
p T[1, 2].sum

U0 = Struct.new(:x)
class U < U0
  def initialize(x) = super(x * 2)
end
p U[4]
u = U
p u[5]

D = Data.define(:a, :b)
class E < D
  def initialize(a:, b: 9) = super(a: a, b: b)
end
p E[1]
p E[1, 2]
p E.new(3)

begin
  S.three(1, 2, 3)
rescue ArgumentError => e
  p e.message
end
