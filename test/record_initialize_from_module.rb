# A module's initialize mixed into a Struct or Data from outside its block, in a program that calls initialize itself.
module Defaults
  def initialize(x:, y: 9) = super(x: x, y: y)
end
P = Data.define(:x, :y)
class P
  include Defaults
end
p P.new(x: 4), P.new(x: 4, y: 5)
D2 = Data.define(:x, :y)
D2.include Defaults
p D2.new(x: 4), D2.new(x: 4, y: 5)
module Twice
  def initialize(a, b = 7) = super(a * 2, b)
end
R = Struct.new(:a, :b) do
  def sum = a + b
end
class R
  prepend Twice
end
p R.new(1), R.new(1, 2).sum
r = R.allocate
r.send(:initialize, 5)
p r
class Q < Struct.new(:a, :b)
  include Twice
end
p Q.new(4)
q = Q.allocate
q.send(:initialize, 5)
p q
T = Struct.new(:a, :b)
class T
  include Twice
  def initialize(x) = super(x + 1)
end
p T.new(1)
