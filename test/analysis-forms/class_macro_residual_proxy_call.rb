# A class-body macro of a module the class extends (through an included
# hook) whose first statement, left as written, calls a method of the same
# name on an object it keeps in an instance variable: the residual reads
# self's name, and the call reaches Proxy#config_param, never the macro, so
# the macro's attr_accessor of a computed name is decided at compile time.
class Proxy
  attr_reader :params
  def initialize(name) = (@name = name; @params = [])
  def config_param(name, type, **kw) = @params << [name, type, kw]
end
module Configurable
  def self.included(mod) = mod.extend(ClassMethods)
  module ClassMethods
    def config_param(name, type = nil, **kwargs)
      (@proxy ||= Proxy.new(self.name)).config_param(name, type, **kwargs)
      attr_accessor(name) unless kwargs[:skip_accessor]
    end
    def proxy = @proxy
  end
end
class Plugin
  include Configurable
  config_param :tag, :string
  config_param :port, :integer, default: 24224
  config_param :hidden, :string, skip_accessor: true
end
pl = Plugin.new
pl.tag = "t"; pl.port = 1
p [pl.tag, pl.port, pl.respond_to?(:hidden), Plugin.proxy.params]
