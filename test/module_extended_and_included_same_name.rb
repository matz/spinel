# A module one class extends and another includes: an instance's call of
# its method and a class's both run it, as in CRuby.
module Params
  def config_param(name) = (@seen ||= []) << name
  def seen = @seen
end
class Proxy
  include Params
end
class Plugin
  extend Params
  config_param :a
end
class Other
  extend Params
end
pr = Proxy.new
pr.config_param(:b)
Other.config_param(:c)
p [Plugin.seen, pr.seen, Other.seen]
