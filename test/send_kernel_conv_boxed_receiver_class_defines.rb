# A Kernel conversion sent to a boxed receiver where a program class
# defines a method of the same name: that class's method for its
# instances, Kernel's for every other value.
class Foo
  def Integer(s) = "Foo#Integer(#{s})"
  def Float(s) = s.size
end
class Bar < Foo; end
class Baz
  private def Integer(s) = :baz
end

p [Foo.new, 5][0].send(:Integer, "3")
p [5, Foo.new][0].send(:Integer, "3")
p [Bar.new, 5][0].send(:Integer, "4")
p [Baz.new, 5][0].send(:Integer, "5")
p [:x, Baz.new][0].send(:Integer, "6")
p [Foo.new, 5][0].send(:Float, "2.5")
p [5, Foo.new][0].send(:Float, "2.5")
x = ARGV.empty? ? Foo.new : 1
p x.send(:Integer, "7")
y = ARGV.empty? ? 1 : Foo.new
p y.send(:Integer, "8")
[Foo.new, 9, "s", nil].each { |v| p v.send(:Integer, "10") }
