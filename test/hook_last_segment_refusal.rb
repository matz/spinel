module A
  class Base
    def self.inherited(k) = puts("A hook #{k}")
  end
end
class Base; end
class X < Base; end
class Y < A::Base; end
puts "done"
