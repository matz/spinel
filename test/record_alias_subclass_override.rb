Row = Struct.new(:x)
class << Row; alias saved []; end
def Row.run = saved(1)
class Child < Row
  def self.saved(x) = :child
end
p Child.run
class Sibling < Row
end
p Sibling.run.class, Sibling.run.x
