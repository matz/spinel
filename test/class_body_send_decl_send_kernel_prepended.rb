# Kernel prepended to Object comes ahead of the program's top-level send, so
# Kernel's send runs the declaration: Spinel keeps the rewrite.
def send(*a)
  puts "mine"
end
Object.prepend(Kernel)
class Foo
  send(:attr_accessor, :v)
end
f = Foo.new
f.v = 3
puts f.v
