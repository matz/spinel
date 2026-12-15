# A macro that passes its block on, `proxy.add(name, &block)`, called with
# no block: the block parameter is nil, and the statement left as written
# passes no block, as `&nil` does. The macro form runs the rest, so the
# attr_* and define_method calls of a name the call gives define on the
# calling class.
RESERVED = %w[@type @id].freeze

class Proxy
  def initialize(name) = (@name = name; @params = {})
  def config_param(name, type = nil, **kwargs, &block)
    @params[name] = [type, kwargs, block_given?]
  end
  attr_reader :params
end

module Configurable
  def self.included(mod) = mod.extend(ClassMethods)

  module ClassMethods
    def configure_proxy_map = (@map ||= {})
    def configure_proxy(mod_name) = (configure_proxy_map[mod_name] ||= Proxy.new(mod_name))
    def config_param(name, type = nil, **kwargs, &block)
      configure_proxy(self.name).config_param(name, type, **kwargs, &block)
      attr_accessor(name) unless kwargs[:skip_accessor] || RESERVED.include?(name.to_s)
    end
  end
end

class Plugin
  include Configurable
  config_param :path, :string
  config_param :count, :integer, default: 3
  config_param :@type, :string
  config_param :secret, :string, skip_accessor: true
end

class Reg
  def self.each_name(n) = (yield n if block_given?; n)
end

class Base
  def self.option(name, &block)
    Reg.each_name(name, &block)
    define_method(name) { name.to_s }
  end
end

class Sub < Base
  option :mode
  option :level
end

pl = Plugin.new
pl.path = "/var"
pl.count = 5
p pl.path, pl.count, Plugin.instance_methods(false).sort
p Plugin.configure_proxy("Plugin").params
p Plugin.method_defined?(:secret), Plugin.method_defined?(:@type)
s = Sub.new
p s.mode, s.level, Sub.instance_methods(false).sort, Base.instance_methods(false)
