# The class-body macro form declines: a block the call passes on that reads
# a local of the class body, which the statements the form writes for the
# call do not hold.
class Registry
  def add(name) = (yield("10") if block_given?)
end
class Base
  def self.registry = (@registry ||= Registry.new)
  def self.param(name, &block)
    p registry.add(name, &block)
    attr_accessor(name)
  end
end
class C < Base
  base = 8
  param(:mode) { |v| v.to_i(base) }
end
p C.instance_methods(false).sort
