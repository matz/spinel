# The program's send is removed again by a send of remove_method before the
# class body runs, so Kernel's send runs the declaration.
def send(*a) = nil
class Object
  __send__(:remove_method, :send)
end
class A
  send(:attr_accessor, :v)
end
p A.method_defined?(:v)
a = A.new
a.v = 5
p a.v
