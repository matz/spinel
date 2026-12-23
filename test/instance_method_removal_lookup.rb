class Parent
  def f = :parent
end
class Child < Parent
  def f = :child
end

saved = Child.instance_method(:f)
class Child
  remove_method :f
end
p Child.instance_method(:f).owner
class Parent
  remove_method :f
end
begin
  p Child.instance_method(:f).parameters
rescue NameError => err
  p err.name, err.receiver
end
class Parent
  def f = :again
end
p Child.instance_method(:f).bind_call(Child.new)
class Child
  undef f
  def respond_to_missing?(*args) = true
  def method_missing(*args) = :other
end
begin
  Child.public_instance_method(:f).bind_call(puts(:too_late))
rescue NameError => err
  p err.message, err.name, err.receiver
end
begin
  missing = Child.instance_method(:f)
  p missing.arity
rescue NameError => err
  p err.name
end
p saved.bind_call(Child.new)

module M
  def f = :m
  undef f
end
begin
  p M.instance_method(:f).super_method
rescue NameError => err
  p err.message, err.name, err.receiver
end

class Restored
  def f = :old
  undef f
end
p Restored.instance_method(:f, &(class Restored; def f = :new; end; nil)).bind_call(Restored.new)

module Replacement
  def f = :module
end
class Wrapped
  def f = :old
  undef f
end
p Wrapped.instance_method(:f, &(class Wrapped; prepend Replacement; end; nil)).owner

class Items < Array
  def item = :own
  remove_method :item
end
def read_name
  p Items.instance_method(:item).name
end
class Other
  def item = :other
end
klass = ARGV.empty? ? Items : Other
begin
  p klass.instance_method(:item).name
rescue NameError => err
  p err.class, err.name
end
module Enumerable
  def item = :inherited
end
read_name
