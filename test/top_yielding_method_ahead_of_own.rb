# A public top-level method that yields, called with a block ahead of a class's
# own later one, answers what the block gives, a nil among them.
def each_part = yield(self)
public :each_part
class K
  attr_accessor :v
  def initialize(v) = @v = v
end
def parts(i) = K.new(i).each_part { |k| k.v if k.v > 1 }
p parts(1), parts(2)
class K
  def each_part = yield(self) || 100
end
p parts(1), parts(2)
