# a class body under another name of the builtin Class reopens it
class Base
  def self.helpers(&b) = class_eval(&b)
end
class App < Base; end
AliasClass = Class
class AliasClass
  def new(*a, &b) = b ? App.helpers(&b) : super
end
Module.new do
  def hi = "hi"
end
p App.method_defined?(:hi), App.new.hi
