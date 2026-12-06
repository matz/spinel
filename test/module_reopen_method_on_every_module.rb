# A method added to Module, by the reopening's own def or a module it
# includes, is reached from every class and module: a bare call in a class
# or module body, a class method's bare call, a class_eval block's, a
# class or module constant (a builtin's among them, Kernel and Comparable
# too), a subclass and a class value. Where Class's reopening has the name
# too, a class answers Class's and a module Module's.
module H
  def from_h = "from_h #{self}"
end
class Module
  include H
  def hello = "hello #{self}"
  def kind_tag = "module #{name}"
end
class Class
  def kind_tag = "class #{name}"
end
class A
  puts hello
  def self.go = hello
end
class B < A; end
module M
  puts hello
end
puts Kernel.hello
puts A.hello
puts B.hello
puts M.hello
puts A.go
puts A.class_eval { hello }
puts [A, String][1].hello
puts String.hello
puts Comparable.hello
puts Module.hello
puts A.kind_tag, M.kind_tag, Kernel.kind_tag, String.kind_tag
puts A.from_h, M.from_h
p A.respond_to?(:hello), M.respond_to?(:hello)
