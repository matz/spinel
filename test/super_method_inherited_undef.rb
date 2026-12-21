# The intermediate owner has no body to select, only an undef.
class Base
  def read = :base
  def self.read = :class
end
class Middle < Base
end
class Child < Middle
  def read = :child
  alias original read
  def read = :new
  def self.read = :subclass
end

child = Child.new
top = child.method(:read)
original = child.method(:original)
klass = Child.method(:read)
unbound = Child.instance_method(:read)
saved = top.super_method
p saved.call, original.super_method.call, klass.super_method.call, unbound.super_method.bind_call(child)

class Middle
  private :read
  undef_method :read
  class << self
    undef read
  end
end
p top.super_method, original.super_method, klass.super_method, unbound.super_method
p saved.call
