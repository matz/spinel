# A send of a Symbol after allocate is the call of that name: a method
# that writes the ivar first sets it, and one that reads it first sees nil
class Sets
  def initialize = (@x = 5; @on = true)
  def setup(v)
    @x = 0
    @on = false
    @x += v
  end
  def x = @x
  def on = @on
end
class Reads
  def initialize = @x = 5
  def setup(v)
    p @x
    @x = v
  end
  def x = @x
end
o = Sets.allocate
o.__send__(:setup, 1)
p o.x, o.on
q = Reads.allocate
q.__send__(:setup, 2)
p q.x
p Sets.new.x, Reads.new.x
