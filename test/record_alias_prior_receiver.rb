Base = Struct.new(:x)
class << Base
  def saved(x) = self
  def wrap = saved(3)
end
class Child < Base; end
p Child.wrap
class << Base
  alias saved []
end
p Child.wrap.class
