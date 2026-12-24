class Base
  attr_reader :v
  def initialize(x) = @v = x
  def reload(x) = initialize(x)
end
class Base
  def initialize(x) = @v = -x
end
b = Base.new(1)
b.reload(2)
p b.v
