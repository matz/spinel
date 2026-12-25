# A method-body extend of a module that undefines an included method still
# compiles when the class answers that name with its own singleton method,
# singleton accessor or singleton alias: those answer before any module the class extends.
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

class E
  def self.x; 7; end
  class << self
    alias_method :y, :x
  end
  def self.activate
    extend W
    nil
  end
end

C.activate
D.activate
E.activate
p C.y
p C.z
p D.y
p D.z
p E.y
p E.z
