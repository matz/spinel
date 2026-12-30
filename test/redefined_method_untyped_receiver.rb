# A method defined twice, called on a receiver the class facts cannot pin:
# the first version takes the arguments as the last one does.
class Packer
  def initialize = @a = []
  def head(n) = (@a << n; self)
  def to_a = @a
end
class Tail
  def initialize = @n = 0
  def head(n) = (@n -= n; self)
  def to_a = [@n]
end
class Point
  def to_mp(pk) = pk.head(2)
  def self.make(pk) = pk.head(20)
  def fill(pk) = pk.head(yield)
end
class Holder
  def initialize(v) = @v = v
end
def held(v, name) = Holder.new(v).instance_variable_get(name)
def pack(v, k)
  held(v, "@v").to_mp(k)
  k.to_a
end
def make(c, k)
  held(c, "@v").make(k)
  k.to_a
end
def fill(v, k)
  held(v, "@v").fill(k) { 3 }
  k.to_a
end
def all(k) = [pack(Point.new, k.new), make(Point, k.new), fill(Point.new, k.new)]
p all(Packer), all(Tail)
class Point
  def to_mp(pk) = pk.head(1)
  def self.make(pk) = pk.head(10)
  def fill(pk) = pk.head(yield + 1)
end
p all(Packer), all(Tail)
