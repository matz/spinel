module Lib; X = 1; end
module Own3
  include Lib if ARGV.size == 4
end
class C6; include Own3; end
p((C6::X rescue :ne))
p C6.const_defined?(:X)
