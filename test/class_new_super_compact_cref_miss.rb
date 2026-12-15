# In the body of a compact `module A::E` the constants looked up are
# A::E's and the top level's, not A's: Class.new(Base) with only an
# A::Base raises NameError, as reading Base there does.
module A
  class Base; end
  module E; end
end

module A::E
  begin
    Bell = Class.new(Base)
  rescue NameError => e
    p e.message
  end
  begin
    Cell = Class.new(Base) do
      def hi = 1
    end
  rescue NameError => e
    p e.message
  end
  begin
    k = Class.new(Base)
    p k
  rescue NameError => e
    p e.message
  end
  p defined?(Bell)
end

# nested modules do reach A
module A
  module E
    Dell = Class.new(Base)
  end
end
p A::E::Dell.superclass

# (a module of the same last name elsewhere changes nothing)
module B
  module Base; end
end
