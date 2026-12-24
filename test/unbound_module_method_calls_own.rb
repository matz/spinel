# An UnboundMethod taken from a module whose method calls others of the module:
# the module's own copies of those are compiled too, through a chain of them, a
# default, a block, and a method of a module it includes.
module Deep
  def deep(a) = a * 10
end

class Other
  def tag(s) = "<#{s}>"
end

module M
  include Deep
  def twice(a) = helper(a) * 2
  def helper(a) = step(a) + 1
  def step(a) = self.deep(a)
  def text(a, b = wrap(a)) = b
  def wrap(a) = Other.new.tag(a)
  def each_twice(list) = list.map { |x| helper(x) }
  def count(n) = n == 0 ? 0 : 1 + count(n - 1)
end

class K
  include M
end

p K.new.twice(3)
p M.instance_method(:twice).name
p M.instance_method(:twice).bind(K.new).call(4)
p M.instance_method(:text).bind_call(K.new, "a")
p M.instance_method(:each_twice).bind(K.new).call([1, 2])
p M.instance_method(:count).bind(K.new).call(3)
p M.instance_method(:twice).owner

# the method is named only here
module Alone
  def outer(a) = inner(a) + "!"
  def inner(a) = a.to_s
end

class User
  include Alone
end

m = Alone.instance_method(:outer)
p m.name, m.arity
p m.bind(User.new).call(5)
