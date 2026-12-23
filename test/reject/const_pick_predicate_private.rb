# A predicate made private from outside its module is not read: CRuby raises
# NoMethodError at the condition.
class Native; end
class Portable; end
module Engine
  def self.on_jruby? = RUBY_ENGINE == "jruby"
end
Engine.private_class_method(:on_jruby?)
Impl = if Engine.on_jruby? then Native else Portable end
class Map < Impl; end
p Map.superclass
