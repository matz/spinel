# The class-body macro form declines: a macro that passes the call's block
# on twice, where CRuby passes one Proc and two copies of the block would
# make two.
class Registry
  def initialize = @blocks = []
  def add(&block) = @blocks << block
  attr_reader :blocks
end
class Base
  def self.registry = (@registry ||= Registry.new)
  def self.param(name, &block)
    registry.add(&block)
    registry.add(&block)
    attr_accessor(name)
  end
end
class C < Base
  param(:path) { 1 }
end
b = C.registry.blocks
p b[0].equal?(b[1]), C.instance_methods(false)
