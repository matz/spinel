# Class.new(X) in the body of a compact `module A::E` takes the class X
# names from where it is written, though a module elsewhere shares its
# last name.
module A
  module E
    class Base; end
  end
end

module A::E
  module Esc
    Base = Class.new(A::E::Base)
    Rooted = Class.new(::A::E::Base)
    class Plain < A::E::Base; end
    Bell = Class.new(Plain)
  end
end

module A::E::Esc
  Deep = Class.new(Base)
end

module B
  module E
    module Base; end
  end
  module Plain; end
end

p A::E::Esc::Base.superclass
p A::E::Esc::Rooted.superclass
p A::E::Esc::Bell.superclass
p A::E::Esc::Deep.superclass
p A::E::Esc::Base.name

# a name that does reach a module still raises
module A::E
  begin
    Bad = Class.new(B::E::Base)
  rescue TypeError => e
    p e.message
  end
end
