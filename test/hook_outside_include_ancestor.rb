module M
  class Base
    def self.inherited(k) = puts("M hook #{k}")
  end
end
class Base; end
module Outer; end
Outer.include(M)
module Outer
  class X < Base; end
end
puts Outer::X.superclass
