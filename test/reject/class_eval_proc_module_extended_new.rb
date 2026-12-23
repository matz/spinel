# a module whose `new` hands its block to class_eval, extended into Module
# through another module, takes the place of the builtin Module.new
module Hook
  def new(&b) = App.helpers(&b)
end
module Wrap
  include Hook
end
class Base
  def self.helpers(&b) = class_eval(&b)
end
class App < Base; end
class Module
  extend Wrap
end
Module.new do
  def hi = "hi"
end
p App.new.hi
