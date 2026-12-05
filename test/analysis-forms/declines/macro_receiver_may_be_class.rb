# The residual's receiver may be the class itself, whose class method of the
# name is the macro: its body, with an attr_accessor of a computed name, may
# run at run time, so the program is refused.
class Proxy
  attr_reader :params
  def initialize = @params = []
  def config_param(name) = @params << name
end
class Plugin
  def self.config_param(name)
    target = name == :self ? self : (@proxy ||= Proxy.new)
    target.config_param(:x) unless name == :x
    attr_accessor(name)
  end
  config_param :tag
end
p Plugin.new.respond_to?(:tag)
