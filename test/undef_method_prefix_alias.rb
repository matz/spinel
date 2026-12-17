# The inherited hook captured Base.restore before any removal in Child.
class Base
  def item = 1
  def self.restore(name)
    p name
    define_method(:item) { 2 }
  end
end
class Child < Base
  def self.restore(name) = :noop
end
class << Base
  alias method_undefined restore
end
class Child
  undef item, item
end
p Child.new.item
