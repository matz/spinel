Base = Struct.new(:x)
class << Base; alias saved []; end
def Base.wrap = saved(3)
class Child < Base
  def self.saved(n) = :override
end
p Child.wrap
