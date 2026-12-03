# A local that only ever holds an ivar's Array, in a class with a
# subclass no code uses (one with its own initialize and a reader), still
# widens the ivar for good when it stores a value of another kind: the
# subclass lays out its own copy of the slot.
class Base
  def initialize = (@a = [1])
  def put = (x = @a; x << "s"; @a)
end
class Sub < Base; end
p Base.new.put

class FBase
  def initialize = (@f = [1.5])
  def put(v) = (x = @f; x << v; @f)
end
class FSub < FBase
  def initialize
    super
    @n = 0
  end
  def f = @f
end
p FBase.new.put(:k)
