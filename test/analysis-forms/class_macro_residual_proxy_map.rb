# fluentd's Configurable: the macro's residual asks a helper of the class
# for its proxy, which keeps proxies in a Hash by the class's name (another
# helper's), and calls the proxy's method of the macro's name. The Hash
# holds only proxies (a class's name is a String, no Class object), so the
# call is an instance's and the macro's attr_accessor is decided.
class Proxy
  attr_reader :name, :params
  def initialize(name) = (@name = name; @params = [])
  def config_param(name, type, **kw) = @params << [name, type, kw]
end
module Configurable
  def self.included(mod) = mod.extend(ClassMethods)
  module ClassMethods
    def configure_proxy_map
      @configure_proxy_map ||= {}
    end
    def configure_proxy(mod_name)
      map = configure_proxy_map
      unless map[mod_name]
        proxy = Proxy.new(mod_name)
        map[mod_name] = proxy
      end
      map[mod_name]
    end
    def config_param(name, type = nil, **kwargs)
      configure_proxy(self.name).config_param(name, type, **kwargs)
      attr_accessor(name) unless kwargs[:skip_accessor]
    end
  end
end
class Plugin
  include Configurable
  config_param :tag, :string
  config_param :port, :integer, default: 24224
end
class Other
  include Configurable
  config_param :path, :string
end
pl = Plugin.new
pl.tag = "t"; pl.port = 1
o = Other.new
o.path = "/x"
p [pl.tag, pl.port, o.path, Plugin.configure_proxy("Plugin").params, Other.configure_proxy("Other").name]
