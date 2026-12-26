# In an instance method of a reopened Array or Hash, a bare `prepend` or
# `include?` is the receiver's own method, not a mixin, even where the
# program defines a module with methods.
module Helper
  def hi = :hi
end

class Array
  def add_first(x) = prepend(x)
  def add_last(x) = self.unshift(x)
end

class Hash
  def has?(k) = include?(k)
end

p [1, 2].add_first(0)
p [3].add_last(1)
p({ a: 1 }.has?(:a))
p({ a: 1 }.has?(:b))
