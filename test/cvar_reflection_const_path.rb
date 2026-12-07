# Class variable reflection on a class named by a constant path, and a
# module the class only extends, whose variables are none of the class's
module S
  module M
    @@m = :value
    def cvar_m
      @@m
    end
  end
  module N
    @@n = :n
  end
  module O
    extend N
  end
  module I
    @@i = :i
  end
  class C
    extend M
    include I
    def self.d?
      self.class_variable_defined?(:@@cvar)
    end
    def self.cvar_c=(v)
      @@cvar = v
    end
  end
end
p S::C.cvar_m
S::C.remove_class_variable(:@@cvar) if S::C.d?
S::C.cvar_c = 1
p S::C.d?
p S::C.remove_class_variable(:@@cvar)
p S::C.d?
p S::N.class_variable_defined?(:@@n)
p S::O.class_variable_defined?(:@@n)
p S::C.class_variable_defined?(:@@m)
p S::C.class_variable_defined?(:@@i)
p S::C.class_variable_get(:@@i)
