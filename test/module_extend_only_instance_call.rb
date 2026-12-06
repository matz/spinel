# A module classes extend and an object extends: a call of the name on an
# instance of another class runs that class's method, and the object's
# runs the module's, as in CRuby.
module Params
  def config_param(name) = (@seen ||= []) << name
  def seen = @seen
end
class Proxy
  def config_param(name) = "proxy #{name}"
end
class Plugin
  extend Params
  config_param :a
end
class Box; end
o = Box.new
o.extend(Params)
o.config_param(:z)
pr = Proxy.new
p [Plugin.seen, pr.config_param(:b), o.seen]
