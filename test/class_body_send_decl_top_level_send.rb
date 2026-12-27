# A top-level def send is Object's, ahead of Kernel's: a class or module body's
# send(:define_method, ...) runs it
def send(*a) = (puts "top #{a.first}"; nil)
class A
  send(:attr_accessor, :v)
end
module M
  send(:define_method, :z) { 1 }
end
p A.method_defined?(:v), M.method_defined?(:z)
