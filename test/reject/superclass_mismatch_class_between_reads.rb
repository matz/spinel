# Two `class C < Base` headers in module M with a `class Base` between them:
# the first reads the top-level Base, the second M's new Base. CRuby raises
# superclass mismatch, so spinel refuses the program.
class Base; end
module M
  class C < Base; end
  class Base; end
  class C < Base
    def x = 1
  end
end
p M::C.new.x
