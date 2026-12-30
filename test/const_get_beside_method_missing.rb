# const_get and const_defined? by a name known only at run time on a value,
# in a program whose classes have a method_missing.
class Miss
  LIMIT = 3
  def initialize(h) = @h = h
  def method_missing(m, *args, &block) = @h.fetch(m) { super }
  def respond_to_missing?(m, all = false) = @h.key?(m) || super
end
class Catcher
  def method_missing(m, *args) = [m, args]
  def respond_to_missing?(m, all = false) = true
end
module Holder
  MAX = 4
  class HolderInner; end
end
p Miss.new({a: 1}).a
def defined_in(owner, name) = owner.const_defined?(name)
def read_from(owner, name) = owner.const_get(name)
%i[Range Miss LIMIT MAX Never].each do |name|
  [Object, Holder, Miss, Catcher.new].each do |owner|
    p [name, owner.class, defined_in(owner, name), (read_from(owner, name) rescue $!.class)]
  end
end
[Miss.new({}), Miss.new({const_defined?: 7}), 5].each do |value|
  p((defined_in(value, :Range) rescue $!.class))
end
p defined_in(Holder, :HolderInner), defined_in(Object, :HolderInner)
