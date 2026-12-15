# `map(&K.method(:make))` answers objects of the program's: a call on one
# of them finds its method, where the Method is the only maker the program
# shows of an object that is read back out of a container.
class MbpThing
  def initialize(x) = @x = x
  def self.make(a) = new(a)
  def y = @x
end
a = [1, 2, 3].map(&MbpThing.method(:make))
p a.first.y
