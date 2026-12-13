# An operator write on a local that took a lambda's answer, which returns
# objects of two subclasses of one class that another value joins.
class Tile
  def initialize(n) = @n = n
  def name = "tile#{@n}"
end
class Red < Tile
  def +(k) = Red.new(@n + k)
end
class Blue < Tile
  def +(k) = Blue.new(@n + k * 10)
end
def pick(i) = i.odd? ? Red.new(i) : Blue.new(i)
puts pick(9).name
make = ->(k) { return Red.new(k) if k.odd?; Blue.new(k) }
t = make.(1)
t += 1
puts t.name
u = make.(2)
u += 1
puts u.name
