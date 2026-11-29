# The class bodies' const_set lowering stays off where the program may
# define a const_set of its own for its class values (here a definer in a
# reopening of Module whose name it cannot read), and this module body's
# const_set stays a call. It used to be skipped as a declaration, and M::K
# was uninitialized when reached; now the call is refused where it stands.
class Module
  def declare(name)
    define_method(name) { name }
  end
end
module M
  class Base; end
  const_set("K", Class.new(Base))
end
p M::K.superclass
