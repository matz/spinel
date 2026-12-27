# a module that prepends itself to Class through self, with a `new` that takes
# a block, takes Module.new's
class Base
  def self.helpers(&b) = class_eval(&b)
end
class App < Base; end
module Hook
  def self.install = Class.prepend(self)
  def new(*a, &b) = b ? App.helpers(&b) : super
end
Hook.install
Module.new do
  def hi = "hi"
end
p App.method_defined?(:hi), App.allocate.hi
