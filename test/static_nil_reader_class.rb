class NilHolder
  attr_reader :foo
  def initialize
    @foo = nil
  end
end

class CustomMethod
  def foo
    123
  end
end

class ParentReader
  attr_reader :bar
  def initialize
    @bar = nil
  end

  def check
    self.bar ? :truthy : :falsy
  end
end

class ChildOverride < ParentReader
  def bar
    456
  end
end

a = NilHolder.new
b = CustomMethod.new
p a.foo ? :truthy : :falsy
p b.foo ? :truthy : :falsy

p ParentReader.new.check
p ChildOverride.new.check
