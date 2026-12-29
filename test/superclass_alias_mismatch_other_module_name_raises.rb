# A superclass mismatch through a constant alias still raises where a
# module of the alias's name sits in another namespace.
class S; end
class U; end
X = U
module Lib; module X; def self.hi = "hi"; end; end
class C < S; end
begin
  class C < X; end
rescue TypeError => e
  puts e.message
end
p Lib::X.hi
