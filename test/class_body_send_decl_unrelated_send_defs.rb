# A class body's send(:attr_accessor, ...) still makes the accessor when the
# program's other send methods can't reach the class body's self.
class B1; private def send(*a) = :b1; end
class B2; def x = :x; alias_method :send, :x; end
class B3; define_method(:send) { |*a| :b3 }; end
S = Struct.new(:a) do
  def send(*x) = :s
end
C = Class.new do
  def send(*a) = :c
end
o = Object.new
class << o
  def send(*a) = :o
end
module N
  class Object
    def send(*a) = :n
  end
  class A
    send(:attr_accessor, :w)
  end
end
class B4
  def m
    def send(*a) = :b4
  end
end
class A
  send(:attr_accessor, :v)
  public_send(:attr_reader, :r)
end
a = A.new
a.v = 3
p a.v
p a.r
n = N::A.new
n.w = 4
p n.w
p B2.new.send
p B3.new.send(1)
p S.new(1).send(2)
p C.new.send(1)
p o.send(1)
