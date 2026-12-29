# `class ::C < ::X` in module Lib, which has a module X of its own: ::X is
# the top-level X, so the header raises superclass mismatch.
class S; end
class U; end
X = U
module Lib; module X; end; end
class C < S; end
module Lib
  begin
    class ::C < ::X; end
  rescue TypeError => e
    puts e.message
  end
end
module Mx; end
class Q; include Mx; end
p 1
