class Base
  attr_reader :v
  def initialize(x) = @v = x
  def reload(x) = initialize(x)
end
class Sub < Base
  def initialize(x) = @v = x * 100
end
s = Sub.new(1)
s.reload(2)
p s.v
