# The wrapper accepts numbers, but initialize can see nil after reassignment.
class Wrap
  def self.new(x)
    x = nil if x < 0
    super
  end
  def initialize(value) = p value
end
class Child < Wrap
  def initialize(value) = p value
end
Wrap.new(7)
Wrap.new(-1)
Child.new(2.5)
Child.new(-1.5)

class Explicit
  def self.new(x)
    x = nil
    super(x)
  end
  def initialize(value = 3) = p value
end
Explicit.new(2)
