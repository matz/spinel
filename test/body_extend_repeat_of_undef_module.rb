# A method-body extend of a module that a class-body extend already brought
# copies nothing, so the undef in the module does not refuse it.
module W
  def y; 1; end
  undef_method :y
  def z; 3; end
end
class C
  extend W
  def self.activate
    extend W
    nil
  end
end
C.activate
p C.z
