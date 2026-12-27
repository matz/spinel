# a class body nested in Object names the builtin Class, whose new `new`
# Module.new may answer
class Base
  def self.helpers(&b) = class_eval(&b)
end
class App < Base; end
class Object
  class Class
    def new(*a, &b) = b ? App.helpers(&b) : super
  end
end
Module.new do
  def hi = "hi"
end
p App.method_defined?(:hi), App.new.hi
