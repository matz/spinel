# The class-body macro form declines: the constant Array the guard reads
# is changed (`RESERVED << x`) by code that may run before the call.
RESERVED = %w[@type]
RESERVED << "label"
class Base
  def self.config_param(name, **kwargs)
    attr_accessor(name) unless RESERVED.include?(name.to_s)
  end
end
class Plugin < Base
  config_param :tag
  config_param :label
end
pl = Plugin.new; pl.tag = "x"; puts pl.tag
p pl.respond_to?(:label)
