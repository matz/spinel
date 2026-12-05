# The class-body macro form declines: the constant holds Arrays, one of
# which code before the call changes through `[]`.
GROUPS = [%w[@type], %w[@id]]
GROUPS[0] << "label"
class Base
  def self.config_param(name, **kwargs)
    attr_accessor(name) unless GROUPS.first.include?(name.to_s)
  end
end
class Plugin < Base
  config_param :tag
  config_param :label
end
pl = Plugin.new; pl.tag = "x"; puts pl.tag
p pl.respond_to?(:label)
