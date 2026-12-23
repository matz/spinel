# ==, eql? and <=> of the program's that the runtime calls (an Array's ==, sort, a
# Hash's lookup) take any operand, whatever the calls written out hand them

class Dx0
  attr_reader :a
  def initialize(a) = @a = a
  def hash = 42
  def eql?(o) = true
end
p Dx0.new(1).eql?(3)
p({Dx0.new(1) => 1}[Dx0.new(2)])
p [Dx0.new(1), Dx0.new(2)].uniq.size

class Dx1
  attr_reader :a
  def initialize(a) = @a = a
  def hash = 42
  def eql?(o) = o.is_a?(Dx1) && o.a == a
end
p Dx1.new(1).eql?("x")
p({Dx1.new(1) => 1}[Dx1.new(1)])
p [Dx1.new(1), Dx1.new(1), Dx1.new(2)].uniq.size

class Dx2
  attr_reader :a
  def initialize(a) = @a = a
  def ==(o) = o.is_a?(Dx2) && o.a == a
end
p Dx2.new(1) == 3
p [Dx2.new(1)] == [Dx2.new(1)]
p [Dx2.new(1)].include?(Dx2.new(1)), [Dx2.new(1), 5].index(Dx2.new(1))

class Dx3
  attr_reader :a
  def initialize(a) = @a = a
  def <=>(o) = o.is_a?(Dx3) ? a <=> o.a : nil
end
p Dx3.new(1) <=> 3
p [Dx3.new(2), Dx3.new(1)].sort.map(&:a), [Dx3.new(2), Dx3.new(1)].min.a

class Basex4
  attr_reader :a
  def initialize(a) = @a = a
  def ==(o) = o.is_a?(Basex4) && o.a == a
  def eql?(o) = self == o
  def hash = a.hash
end
class S1x4 < Basex4; end
class S2x4 < Basex4; end
p S1x4.new(1) == S1x4.new(1)
p [S2x4.new(1)] == [S2x4.new(1)]
p [S1x4.new(1)] == [S2x4.new(1)]
p [S2x4.new(1)].include?(S1x4.new(1))
p S1x4.new(1).eql?(S1x4.new(1))
p [S1x4.new(1), S2x4.new(1), S2x4.new(1)].uniq.size

class Vx5
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> (o.is_a?(Vx5) ? o.v : o)
end
p Vx5.new(1) < 3, Vx5.new(1) == 1
p [Vx5.new(3), Vx5.new(1)].sort.map(&:v), [Vx5.new(3), Vx5.new(1)].max.v
p [Vx5.new(1)] == [Vx5.new(1)], Vx5.new(2).clamp(Vx5.new(3), Vx5.new(4)).v
p Vx5.new(2).between?(1, 3)

module Mx6
  def hash = 42
  def eql?(o) = true
end
Sx6 = Struct.new(:a, :b) { include Mx6 }
s = Sx6.new(1, 2)
p s.eql?(3)
p({s => 1}[Sx6.new(5, 6)])
class Cx6 < Struct.new(:a)
  include Mx6
end
p({Cx6.new(1) => 1}[Cx6.new(2)])
p({s => 1}[Cx6.new(2)])
p({s => 1, Cx6.new(3) => 2}.size)
