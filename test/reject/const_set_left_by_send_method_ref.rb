# The class bodies' const_set lowering stays off where a program's definer
# may define a const_set: here the definer's name is a parameter, and a
# Method object of the definer made through a send
# (`M.send(:method, :declare)`) passes it a name the scan cannot read, so
# the body's const_set is left as written, a call Spinel refuses.
class Module
  def declare(name) = define_method(name) { name }
end
module M
  class Base; end
  M.send(:method, :declare).call(:const_set) if ENV["X"]
  const_set("K", Class.new(Base))
end
p M::K.superclass
