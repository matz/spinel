# `X = U` then `class E < X` over `class E < S`, with a module Lib::X
# elsewhere: the header raises superclass mismatch, as in CRuby.
class S; end
class U; include Comparable; end
X = U
module Lib; module X; end; end
class E < S; end
begin
  class E < X; end
rescue TypeError => e
  puts e.message
end
