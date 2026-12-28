# A class body's send(:attr_accessor, ...) still makes the accessor when the
# program's own send never runs first or hands on to Kernel's.
def setup = Object.define_method(:send) { |*a| :no }
x = nil
x and def public_send(*a) = :no
Module.define_method(:__send__) { |*a, &b| super(*a, &b) } if x
def send(*a, &b) = __send__(*a, &b)
class A
  send(:attr_accessor, :v)
  public_send(:attr_reader, :r)
end
a = A.new
a.v = 3
p a.v
p a.r
