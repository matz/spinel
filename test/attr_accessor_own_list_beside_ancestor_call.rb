# An attr_* call in an inherited class method makes the accessors the own
# methods of the class the method runs on alone. Where a call of the method
# in a class body defines them there and another call runs the method
# body, a subclass that never calls it lists none as its own, while one
# that calls it does.
class Base
  def self.param(name, **opts)
    attr_accessor(:path) if name == :path && !opts[:skip]
  end
end

class C < Base
  param :path
end

class C2 < C; end

class C3 < C; end

C.param :hidden
C3.param :path

p C.instance_methods(false).sort, C2.instance_methods(false).sort, C3.instance_methods(false).sort
p C2.public_instance_methods(false).sort, C2.method_defined?(:path, false), C3.method_defined?(:path, false)
p C2.method_defined?(:path), C2.new.respond_to?(:path=)
x = C2.new
x.path = "/c2"
y = C3.new
y.path = "/c3"
p x.path, y.path

# the same through a module the classes extend, with keyword options
module ClassMethods
  def config_param(name, **opts)
    attr_accessor(:level) unless opts[:skip_accessor]
  end
end

class Plugin
  extend ClassMethods
  config_param :level
  config_param :secret, skip_accessor: true
end

class SubPlugin < Plugin; end

p Plugin.instance_methods(false).sort, SubPlugin.instance_methods(false).sort
p SubPlugin.method_defined?(:level, false), SubPlugin.method_defined?(:level=)
s = SubPlugin.new
s.level = 2
p s.level
