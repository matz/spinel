# The class-body macro form declines: a block the call passes on that defines
# a singleton method on a local of the class body, which the def's receiver
# reads where the block stands.
class Registry
  def add(name, &b) = (@b = b)
  def run = @b.call
end
class Base
  def self.registry = (@registry ||= Registry.new)
  def self.param(name, &block)
    registry.add(name, &block)
    attr_accessor(name)
  end
end
class C < Base
  target = Object.new
  param(:x) do
    def target.hi = :hi
  end
  TARGET = target
end
C.registry.run
p C::TARGET.hi
