# The parent is selected by super_method. Binding changes self, even
# after a redefinition, and never redispatches through the override.
class Parent
  def self.read(x = self) = [x, :first]
end
class Child < Parent
  def self.read = :child
end
class Other < Parent
end

top = Child.method(:read)
saved = top.super_method.unbind
p saved.bind_call(Child)
class Parent
  def self.read(x, k:) = [self, x + k]
end
p saved.bind_call(Other)
p top.super_method.unbind.bind_call(Child, 3, k: 4)

# The old entry passes a boxed block result through the conditional.
class Parent
  def self.apply(x) = [self, block_given? ? yield(x) : :none]
end
class Child
  def self.apply = :child
end
action = Child.method(:apply).super_method.unbind
class Parent
  def self.apply(x) = :later
end
p action.bind_call(Child, 4) { |x| x * 2 }
p action.bind_call(Child, 4)
