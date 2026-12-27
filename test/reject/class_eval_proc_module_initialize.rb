# Module.new hands its block to the program's own Module#initialize, which
# keeps it for class_eval
class Base
  def self.helpers(&b) = class_eval(&b)
  def self.new(*a) = super
end
class Module
  def initialize(&b)
    $seen = b
  end
end
M = Module.new do
  def hi = "hi"
end
Base.helpers(&$seen)
p Base.allocate.hi
