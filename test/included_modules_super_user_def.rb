class Base
  def self.included_modules = super.first(1)
end
module Mx; end
class Q < Base; include Mx; end
p Q.included_modules
