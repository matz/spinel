# The class-body macro form declines: a method answering the constant's
# Array itself (`each`) whose answer is kept, not dropped as a statement.
RESERVED = %w[@type]
E = RESERVED.each { |r| r }
E << "label"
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
