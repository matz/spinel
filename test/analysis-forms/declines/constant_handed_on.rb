# The class-body macro form declines: the constant Array the guard reads
# is handed on (`KEEP = RESERVED`), to code that may change it.
RESERVED = %w[@type]
KEEP = RESERVED
KEEP << "label"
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
