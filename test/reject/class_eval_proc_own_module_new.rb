# class_eval(&block) where the program's own Module.new hands its block on: a
# def in it may become the Proc, so the class_eval stays refused
class Module
  def self.new(*a, &b)
    $seen = b
    super()
  end
end
class Base
  def self.helpers(&block) = class_eval(&block)
end
K = Module.new do
  def hi = "hi"
end
class App < Base; end
App.helpers(&$seen)
puts App.new.hi
