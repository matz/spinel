module Cache
  Coder = 1
end
module Lib
end
Lib.const_set(:Coder, 2)
p defined?(Lib::Coder)
p(defined?(Lib::Coder) ? Lib::Coder : :none)
