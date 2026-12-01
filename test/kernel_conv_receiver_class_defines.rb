# Kernel's conversion called on a nil, boxed or untyped receiver is Kernel's only where no class of the program
# defines a method of the name: a receiver that holds an instance of a class that defines it calls that method.
# Inference types the call and emission renders it by the same answer.
class Foo
  def Integer(x) = "mine #{x}"
  def Float(x) = "mine #{x}"
  def Array(x) = "mine #{x}"
  def Hash(x) = "mine #{x}"
  def String(x) = "mine #{x}"
  def Rational(x) = "mine #{x}"
  def Complex(x) = "mine #{x}"

  def go = self.Float("1.5")
  def via_send = send(:Integer, "7")
end

class Holder
  def initialize
    @o = nil
  end

  def set(x)
    @o = x
  end

  def conv = @o.Float("3.5")
end

v = [Foo.new, nil].first
puts v.Float("1.5")
w = [Foo.new, 1].first
puts w.Float("2.5")
puts v.Integer("3")
puts v.Array(4)
puts w.Hash(5)
puts v.String(6)
puts w.Rational("1/3")
puts v.Complex("1+2i")
puts Foo.new.go
puts Foo.new.via_send
h = Holder.new
h.set(Foo.new)
puts h.conv

# a receiver that holds none of them gets Kernel's conversion by send, for the names a class defines too
n = [nil, Foo.new].first
puts n.send(:Float, "4.5")
m = [1, Foo.new].first
puts m.send(:Integer, "8")
puts m.send(:Array, 9).inspect
