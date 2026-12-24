module A
  class Base
    def self.inherited(k) = puts("A hook #{k}")
  end
end
class Base; end
B = A::Base
class Y < B; end
class Z < Base; end
puts "done"
