# `class C < Base` in `module A; module M` reads A::Base, and in a reopening
# `module A::M` it reads the top-level Base: the same text, two classes.
# CRuby raises superclass mismatch, so spinel refuses the program.
class Base; end
module A
  class Base; end
  module M
    class C < Base; end
  end
end
module A::M
  class C < Base
    def x = 1
  end
end
p A::M::C.new.x
