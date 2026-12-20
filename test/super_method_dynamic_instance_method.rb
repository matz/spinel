# A parent lookup needs the captured function even in a program
# without bind or bind_call.
class Base
  def render(x) = x
end
class Child < Base
  def render = :child
end
class Other
  def render = :other
end

def read(k)
  source = k.instance_method(:render)
  parent = source.super_method
  if parent
    p parent.class, parent.name, parent.owner, parent.arity, parent.super_method
  else
    p nil
  end
end

read(Child)
read(Other)
