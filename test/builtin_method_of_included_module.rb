# method(:name) on a builtin receiver, the name a module's that the class includes
module Zz
  def zz(a, b = 2) = [self, a, b]
  def each_way = yield(self)
  def succ = :mine
end
module Deep
  def deep = :deep
end
module Mid
  include Deep
end
class Integer
  include Zz
  include Mid
end
class String
  include Zz
end
class Range
  include Zz
end
class Array
  include Zz
end
class Hash
  include Zz
end
class Symbol
  include Zz
end
class NilClass
  include Zz
end
m = 5.method(:zz)
p m.call(1), m.call(1, 3), m.arity, m.name, m.owner, m.receiver
p "s".method(:zz).call(1), (1..2).method(:zz).call(1), [1].method(:zz).call(1)
p({ a: 1 }.method(:zz).call(1), :s.method(:zz).call(1), nil.method(:zz).call(1))
p 5.method(:deep).call, 5.method(:each_way).call { |v| v + 1 }
p 5.succ, 5.method(:succ).call
p Integer.instance_method(:zz).bind(7).call(0)
x = [1, "s"][ARGV.size]
p x.method(:zz).call(4)
begin
  5.method(:yy)
rescue NameError => e
  puts e.message
end
# the owner is the module that defines the method, through an include in an include or a prepend
module Inner
  def inner = :inner
  def both = :inner
end
module Outer
  include Inner
  def both = :outer
end
module Under
  include Outer
end
module Front
  def front = :front
end
module Behind
  prepend Front
  def front = :behind
end
class Integer
  include Under
  include Behind
end
class String
  include Outer
end
p 5.method(:inner).owner, 5.method(:both).owner, 5.method(:front).owner, "s".method(:inner).owner
p 5.method(:both).call, 5.method(:front).call, Integer.instance_method(:inner).owner, 5.method(:inner).unbind.owner
