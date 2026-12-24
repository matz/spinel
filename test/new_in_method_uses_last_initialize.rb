class K
  attr_reader :v
  def initialize(x) = @v = x
end
def mk(x) = K.new(x)
p mk(1).v
class K
  def initialize(x) = @v = x + 100
end
p mk(2).v
