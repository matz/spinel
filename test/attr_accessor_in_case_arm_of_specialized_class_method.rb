# An attr_* call that ends a `case` arm of an inherited class method that
# the compiler specializes for each class (it reads the class's own
# @registry and passes its block on) defines the accessors only on the
# class that runs it: where the arm's value is the method's, a sibling
# that never ran that arm does not get them.
class Registry
  def initialize = @names = []
  def add(name, &block) = @names << name
  attr_reader :names
end

class Base
  def self.registry = (@registry ||= Registry.new)

  def self.param(name, &block)
    registry.add(name, &block)
    case name
    when :path then attr_accessor(:path)
    when :count then attr_accessor(:count)
    end
  end
end

class C < Base
  param :path
  param :count
end

class D < Base
  param :path
end

c = C.new
c.count = 3
c.path = "/tmp"
p c.count, c.path, C.registry.names, D.registry.names
p C.instance_methods(false).sort, D.instance_methods(false).sort
p D.method_defined?(:count=), D.new.respond_to?(:count), D.method_defined?(:path=)
p Base.instance_methods(false).sort
