# An attr_* call with no receiver in an instance method of a module that
# classes only extend defines the accessors on the class the method runs
# on: each class that calls it, not the module nor the classes that extend
# it without the call.
class Proxy
  def initialize = @params = []
  def add(name, &block) = @params << name
  attr_reader :params
end

module ClassMethods
  def proxy = (@proxy ||= Proxy.new)

  def config_param(name, type = nil, **kwargs, &block)
    proxy.add(name, &block)
    unless kwargs[:skip_accessor]
      case name
      when :path then attr_accessor(:path)
      when :count then attr_accessor(:count)
      end
    end
  end

  def flag_attr
    attr_reader(:flag)
  end
end

class C
  extend ClassMethods
  config_param :path, :string
  config_param :count, :integer
  config_param :hidden, skip_accessor: true
end

class C2 < C; end

class D
  extend ClassMethods
  config_param :path
end

class E
  extend ClassMethods
end

c = C.new
c.path = "/tmp"
c.count = 3
p c.path, c.count, C.proxy.params
p C.instance_methods(false).sort, C2.instance_methods(false).sort
p D.instance_methods(false).sort, E.instance_methods(false).sort
p C2.method_defined?(:path), E.new.respond_to?(:path), ClassMethods.instance_methods(false).sort
x = C2.new
x.count = 4
p x.count

E.flag_attr
p E.new.flag, E.instance_methods(false).sort, D.method_defined?(:flag)

# the shape a module's included hook makes: its ClassMethods extended onto each includer
module Conf
  def self.included(mod)
    mod.extend(Ops)
  end

  module Ops
    def option(name, &block)
      attr_accessor(:level)
    end
  end
end

class Base
  include Conf
  option :level
end

class Sub < Base; end

class Other
  include Conf
end

s = Sub.new
s.level = 2
p s.level, Other.new.respond_to?(:level), Base.instance_methods(false).sort, Sub.instance_methods(false).sort
