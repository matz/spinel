# An attr_accessor with a literal name in an inherited class method that
# the compiler specializes for each class (its body reads the class's own
# instance variable) and cannot run ahead of time (it hands its block on):
# the method defines it on the class it runs on, as in CRuby, and not on
# the superclass or a sibling that has not run it.
class Registry
  def initialize = @names = []
  def add(name, &block) = @names << name
  attr_reader :names
end
class Base
  def self.registry = (@registry ||= Registry.new)
  def self.path_param(&block)
    registry.add(:path, &block)
    attr_accessor(:path)
  end
end
class C < Base
  path_param
end
class D < Base; end
c = C.new
p c.path
c.path = "/tmp"
p c.path, C.registry.names
p C.instance_methods(false).sort, D.instance_methods(false).sort, Base.instance_methods(false).sort
p C.new.respond_to?(:path=), D.new.respond_to?(:path=)
