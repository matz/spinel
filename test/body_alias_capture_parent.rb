# super_method looks past the original definition, even when the alias
# has changed since the Method was saved.
class Parent
  def read = 42
end
class Child < Parent
  def read = 1
  def save
    alias saved read
  end
end

c = Child.new
c.save
first = c.method(:saved)
unbound = Child.instance_method(:saved)
class Child
  def read = 2
end
c.save
p first.super_method.name, first.super_method.call
p unbound.super_method.owner, unbound.super_method.bind_call(c)
p [first].first.super_method&.name
p first.call, c.method(:saved).call
