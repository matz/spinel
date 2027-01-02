# A call of define_singleton_method runs the program's own method of the name where the class or the object has one
class Recorder
  define_singleton_method(:before) { 0 }
  def self.define_singleton_method(name, &block) = p([:own, name, block.arity])
  define_singleton_method("first") { 1 }
  self.define_singleton_method(:second) { |a, k: 1| a }
  p define_singleton_method(:third) { 3 }
  def self.later = define_singleton_method(:fourth) { 4 }
end
Recorder.later
Recorder.define_singleton_method(:fifth) { 5 }
p Recorder.before, Recorder.respond_to?(:first), Recorder.respond_to?(:fourth)

# ...in a subclass, and from a module the class is extended with
class Sub < Recorder
  define_singleton_method(:sixth) { 6 }
end
module Quiet
  def define_singleton_method(name, &block) = puts("quiet #{name}")
end
class Extended
  extend Quiet
  define_singleton_method(:seventh) { 7 }
end

# A class without one keeps the builtin
class Plain
  define_singleton_method(:eighth) { |a, k: 1| [a, k] }
end
p Plain.eighth(1), Plain.eighth(1, k: 2)

# On self in an instance method
class Node
  def initialize = @log = []
  def define_singleton_method(name, &block) = @log << name
  def go = define_singleton_method(:ninth) { 9 }
  def log = @log
end
node = Node.new
node.go
p node.log, node.respond_to?(:ninth)
