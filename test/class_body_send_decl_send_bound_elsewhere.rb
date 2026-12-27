# A class body's send(:attr_accessor, ...) still makes the accessor when the
# program's own send hands on through a helper made by define_method, or
# through a parameter default.
Object.define_method(:dispatch) { |*a| __send__(*a) }
def send(*a) = dispatch(*a)
def public_send(name, value, unused = __send__(name, value))
  nil
end
class A
  send(:attr_accessor, :v)
  public_send(:attr_reader, :r)
end
a = A.new
a.v = 3
p a.v
p a.r
