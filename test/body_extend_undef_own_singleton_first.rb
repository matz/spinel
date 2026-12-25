# A method-body extend of a module that undefines an included method still
# compiles when the class answers that name with its own singleton method or
# singleton accessor: those answer before any module the class extends.
module M
  def y; 1; end
end

module W
  include M
  undef_method :y
  def z; 3; end
end

class C
  def self.y; 9; end
  def self.activate
    extend W
    nil
  end
end

class D
  class << self
    attr_reader :y
  end
  @y = 8
  def self.activate
    extend W
    nil
  end
end

C.activate
D.activate
p C.y
p C.z
p D.y
p D.z
