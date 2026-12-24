# a module with a `new` of its own, mixed into a class of the program alone (one
# named Class, nested in a module), takes no Module.new
module Copier
  def new = clone
end
module Tools
  class Class
    include Copier
    def name = "tools"
  end
end
class Base
  def self.helpers(&b) = class_eval(&b)
end
class App < Base; end
M = Module.new do
  def hi = "hi"
end
class App; include M; end
p App.new.hi, Tools::Class.new.new.name
