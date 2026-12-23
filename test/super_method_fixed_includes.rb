# An include behind the parent's own method cannot choose its version.
module Fallback
  def read = :fallback
end
class Parent
  include Fallback
  def read = :old
end
class Child < Parent
  def read = :child
end

child = Child.new
top = child.method(:read)
unbound = Child.instance_method(:read)
saved = top.super_method
p saved.call, unbound.super_method.bind_call(child)

class Parent
  def read = :new
end
p top.super_method.call, unbound.super_method.bind_call(child), saved.call

# An unrelated earlier lookup must not keep an unreachable body alive.
module OtherFallback
  def value = :fallback
end
class OtherParent
  include OtherFallback
  def value = self.singleton_class.ancestors
end
class OtherChild < OtherParent
  def value = :child
end
p OtherChild.new.method(:value).super_method.arity
class OtherParent
  def value = :current
end
p OtherChild.new.method(:value).super_method.call
