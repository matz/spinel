# The class-body macro form declines: a block the call passes on that breaks,
# which ends the macro call itself, so the statements after it do not run.
class Registry
  def add(name) = yield(name)
end
class Base
  def self.registry = (@registry ||= Registry.new)
  def self.param(name, &block)
    registry.add(name, &block)
    attr_accessor(name)
  end
end
class C < Base
  param(:x) { |n| break }
  param(:y) { |n| n }
end
p C.method_defined?(:x), C.method_defined?(:y)
