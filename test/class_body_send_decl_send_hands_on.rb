# A class body's send(:attr_accessor, ...) still makes the accessor when the
# program's own send hands on to Kernel's through a helper or an alias.
def helper(*a, &b) = __send__(*a, &b)
def send(*a, &b) = helper(*a, &b)
alias my_public_send public_send
alias public_send my_public_send
class A
  send(:attr_accessor, :v)
  public_send(:attr_reader, :r)
end
a = A.new
a.v = 3
p a.v
p a.r
