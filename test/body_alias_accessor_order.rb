# The alias and the reader replace the same entry in either order.
class Sample
  def initialize
    @value = 7
    @other = 8
  end

  attr_reader :other
  def original = 1

  def self.install
    alias_method :value, :original
    alias other original
  end
end

s = Sample.new
p s.respond_to?(:value), s.other
Sample.install
p s.value, s.other
class Sample
  attr_reader :value
end
p s.value, s.send(:value), s.other

# No read between the alias and the replacement.
class Later
  def original = 1
  def self.install
    alias_method :copied, :original
  end
end
Later.install
class Later
  attr_reader :copied
end
p Later.new.copied

# A class that inherits a slot has no local definition history for it.
class Parent
  attr_reader :inherited_value
end
class Child < Parent; end
class Grandchild < Child; end
p Grandchild.new.inherited_value
