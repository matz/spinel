# `Class.new(A::E::Base)` in a compact `module A::E` body finds A::E::Base
# when A::E is opened under an `if` (or `unless`) in A's body: that module
# is A's, as Ruby's lexical scope makes it, not a top-level E, and a module
# of the same last names elsewhere (B::E::Base) is not it.
module A
  if ARGV.empty?
    module E
      class Base; end
    end
  end
end
module A::E
  K = Class.new(A::E::Base)
  L = Class.new(Base)
end
module C
  unless ARGV.size > 5
    module E
      class Base; end
    end
  else
    puts "never"
  end
end
module C::E
  K = Class.new(C::E::Base)
end
module B
  module E
    module Base; end
  end
end
p A::E::K.superclass, A::E::L.superclass, C::E::K.superclass
p A::E::K.new.is_a?(A::E::Base)
