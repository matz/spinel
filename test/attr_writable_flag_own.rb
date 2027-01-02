# attr :x, true beside methods named attr and class_eval that a class body does not reach, or does
class Node
  def attr(name) = "node #{name}"
end
class A
  attr :x, true
end
a = A.new
a.x = 3
p a.x, Node.new.attr(1)

class Builder
  def method_missing(n, *a) = puts("#{n} #{a.inspect}")
  def respond_to_missing?(*) = true
  def class_eval(&b) = instance_eval(&b)
end
Builder.new.class_eval { attr :y, true }
