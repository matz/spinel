Base = Struct.new(:x)
class Base
  class << self
    alias saved []
  end
  def self.new(x) = :other
  def self.make
    saved(3)
    self.new(1)
  end
end
class Child < Base
end
p Child.make
