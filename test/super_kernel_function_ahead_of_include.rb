# A super that goes past Object reaches Kernel's own function before the method of a module Kernel includes
module N
  def puts(*a) = super("n", *a)
  def format(f, *a) = "n" + super
  def zed(x) = [:n, x]
end
module Kernel
  include N
end
puts "c"
class Object
  prepend N
end
puts "y"
p format("%d", 3), zed(4)

class A
  def puts(*a) = super("a", *a)
  def go = puts("b")
  def zed(x) = [:a, *super]
end
A.new.go
p A.new.zed(1)
class B
  def go = format("%x", 255)
end
p B.new.go
