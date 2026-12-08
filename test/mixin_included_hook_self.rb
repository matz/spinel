# In an included hook that acts on the class, self is still the module: a receiverless
# call that answers about self is the module's.

module Feature
  @mark = :m
  def self.included(base)
    base.extend(Inner)
    puts name
    p instance_variable_defined?(:@mark), instance_variable_defined?(:@none)
    p instance_variable_get(:@mark)
    p const_defined?(:Inner), ancestors.first, self
  end
  module Inner
    def cm = :cm
  end
end

class A
  include Feature
end

p A.cm
