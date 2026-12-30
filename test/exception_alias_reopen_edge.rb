# Qualified class headers inside another module resolve their first segment
# lexically before constructing frames for builtin-alias ivar lowering.

module N
  class C
    class String
      def initialize(x) = (@x = x)
      def x = @x
    end
  end
end

module M
  class N::C
    E = String
    class E
      def y = @x
    end
  end
end

p N::C::E.new(77).y

# Deferred constant writes inside nested qualified headers retry after
# namespace definitions become available and mark earlier aliases ambiguous.
module M2
  module N2; end
  class N2::C2
    module D2; class K2; end; end
  end
end
M2::N2::C2::D2::K2::E2 = String
module M2
  class N2::C2
    class D2::K2
      E2 = Array
    end
  end
end
p M2::N2::C2::D2::K2::E2

# Pending class_eval writes inside qualified class headers resolve using
# the alias table so stale builtin aliases are invalidated.
class Plain3
  def initialize(x) = (@x = x)
end
module M3
  module N3; class C3; E3 = String; end; end
  class N3::C3
    class_eval "E3 = Plain3"
    class E3
      def read = @x
    end
  end
end
p M3::N3::C3::E3
