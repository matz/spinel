# define_singleton_method on an object of a BasicObject subclass that
# includes Kernel, after a `def e.single` gave the object a singleton class.
class E < BasicObject
  include ::Kernel
  def initialize(v) = @v = v
end
def try(t)
  r = yield
  ::Kernel.puts "#{t}: #{r.inspect}"
end
e = E.new(4)
def e.single = @v + 1
e.define_singleton_method(:two) { 2 }
::Kernel.p e.two
::Kernel.p e.single
try(:dsm) { e.define_singleton_method(:three) { @v + 3 }; e.three }
try(:single) { e.single }
f = E.new(10)
def f.single = @v
f.define_singleton_method(:plus) { |n| @v + n }
::Kernel.p f.plus(5)
::Kernel.p e.two + f.single
