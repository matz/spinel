# fluentd's config_param: the guard reads a constant of another module by
# its path, whose value is another constant's Hash#keys
# (`RESERVED_PARAMETERS = RESERVED_PARAMETERS_COMPAT.keys`), through a module
# extended by an included hook; a reserved name defines nothing.
module Fluent
  module Config
    class Element
      RESERVED_PARAMETERS_COMPAT = {
        '@type' => 'type',
        '@id' => 'id',
        '@log_level' => 'log_level',
        '@label' => nil,
      }
      RESERVED_PARAMETERS = RESERVED_PARAMETERS_COMPAT.keys
    end
  end
end
module Configurable
  def self.included(mod)
    mod.extend(ClassMethods)
  end
  module ClassMethods
    def config_param(name, type = nil, **kwargs, &block)
      @defaults ||= {}
      @defaults[name] = kwargs[:default]
      attr_accessor(name) unless kwargs[:skip_accessor] || Fluent::Config::Element::RESERVED_PARAMETERS.include?(name.to_s)
    end
    def defaults = @defaults
  end
end
class Plugin
  include Configurable
  config_param :tag, :string
  config_param :port, :integer, default: 24224
  config_param :@type, :string, default: "x"
end
pl = Plugin.new
pl.tag = "t"; pl.port = 1
puts pl.tag, pl.port
p pl.respond_to?(:"@type")
p Plugin.defaults
