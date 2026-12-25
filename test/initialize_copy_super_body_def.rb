# A super in initialize_copy runs the def a method body has made, though a
# plain one of the same class or of the one above comes later.
class Root; end
class Patched < Root; end
class Copy < Patched
  attr_accessor :list
  def initialize_copy(orig) = (super; puts "Copy")
end
def patch
  Patched.class_eval { def initialize_copy(orig) = (@list = orig.list.dup; puts "patched") }
end
patch
a = Copy.new
a.list = [1]
b = a.dup
b.list << 2
p a.list, b.list
class Root
  def initialize_copy(orig) = puts("Root")
end
c = a.clone
c.list << 3
p a.list, c.list
