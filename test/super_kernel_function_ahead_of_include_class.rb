# ...and so does the super of a program class's method, where only Kernel includes the module
module N
  def puts(*a) = super("n", *a)
  def to_s = "n" + super
  def zed(x) = [:n, x]
end
module Kernel
  include N
end
class A
  def puts(*a) = super("a", *a)
  def go = puts("b")
  def to_s = "a" + super[0, 4]
  def zed(x) = [:a, *super]
end
A.new.go
puts "c"
p A.new.to_s, A.new.zed(1)
