# A class body's send(:attr_accessor, ...) still makes the accessor when the
# program's own send hands on to Kernel's, or comes after the class body.
alias send public_send
private def public_send(*a, &b) = super
class A
  send(:attr_accessor, :v)
  public_send(:attr_reader, :r)
end
class Module
  def send(*a) = :late
end
def send(*a) = :late
Object.define_method(:public_send) { |*a| :late }
a = A.new
a.v = 3
p a.v
p a.r
p A.send(:x)
