# A class named Kernel inside another class answers sleep with its own method;
# Kernel's own is still the one outside it.
class Outer
  class Kernel
    def self.sleep(*a) = [:mine, a]
    def self.format(*a) = [:format, a]
  end
  def go(*a) = Kernel.sleep(*a)
  def one = Kernel.sleep(3)
  def none = Kernel.sleep
  def fmt = Kernel.format("x", 1)
  def real = ::Kernel.sleep(0)
end
o = Outer.new
p o.go(1, 2), o.go, o.one, o.none, o.fmt, o.real
p Outer::Kernel.sleep(4)
p Kernel.sleep(0), sleep(0)
