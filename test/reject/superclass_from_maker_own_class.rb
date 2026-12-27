# A superclass that a method call returns. The Class in scope is the program's own.
module M
  class Class
    def self.new = Base
  end
  class Base
    def x = 1
  end
  class S < Class.new { def x = 2 }; end
  p S.new.x
end
