class Root
  def read = :root
end
class Parent < Root
  def read = :parent
end
class Child < Parent
  def read = :child
end

method = [Child.instance_method(:read)].first
parent = method.super_method
p parent.owner
p parent == Parent.instance_method(:read)
p parent.super_method.owner
p parent.super_method.super_method
