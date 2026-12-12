# A module's mixin hook that extends its parameter, `base.extend(M)`, mixes
# M into the class that includes the module, not into an object: an
# attr_* call in a class method that passes its block on still defines
# the accessors on the class that calls the method.
class Registry
  def initialize = @names = []
  def add(name, &block) = @names << name
  attr_reader :names
end

class Base
  def self.registry = (@registry ||= Registry.new)

  def self.param(name, &block)
    registry.add(name, &block)
    attr_accessor(:path)
  end
end

class C < Base
  param :path
end

module Hooked
  def self.included(base)
    base.extend(ClassSide)
  end

  module ClassSide
    def option(name, &block)
      attr_reader(:level)
    end
  end
end

module Extended
  class << self
    def extended(base)
      base.extend(Hooked::ClassSide)
    end
  end
end

class D
  include Hooked
  option :level
end

class E
  extend Extended
end

c = C.new
c.path = "/tmp"
p c.path, C.registry.names, C.instance_methods(false).sort
p D.new.level, D.instance_methods(false).sort, E.respond_to?(:option)
