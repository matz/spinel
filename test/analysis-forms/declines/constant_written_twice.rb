# The class-body macro form declines: the constant the guard reads is
# written twice.
RESERVED = %w[@type]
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
RESERVED = %w[label]
