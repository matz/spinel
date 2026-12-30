class Parent
  def initialize(&block) = instance_eval(&block)
  def label = :parent
end
class Child < Parent
  def label = :child
end
Parent.new { p label }
Child.new { p label }

class Grandchild < Child
  def label = :grandchild
end
Grandchild.new { p label }

class Parent
  def run(&block) = instance_exec(42, &block)
end
Child.new {}.run { |x| p [label, x] }
