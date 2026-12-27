module Dropped; def dropped = 2; end
module Drops
  extend Dropped
end
class DropK
  extend Dropped
end
module Dropped; remove_method :dropped; end
p Drops.respond_to?(:dropped)
p DropK.respond_to?(:dropped)
begin
  Drops.dropped
rescue NoMethodError => e
  puts e.message
end
module Undef; def gone = 1; end
class UK
  extend Undef
  include Undef
end
module Undef; undef_method :gone; end
p UK.respond_to?(:gone), UK.new.respond_to?(:gone), UK.method_defined?(:gone)
module RD; def m = 2; def n = 3; end
module RE; include RD; end
class RA; extend RD; end
class RB; extend RE; end
class RC < RA; end
module RX; extend RD if ARGV.size == 0; end
p RA.respond_to?(:m), RB.respond_to?(:m), RC.respond_to?(:m), RX.respond_to?(:m)
module RD; remove_method :m; end
p RA.respond_to?(:m), RB.respond_to?(:m), RC.respond_to?(:m), RX.respond_to?(:m), RA.respond_to?(:n)
module RD; def m = 5; end
p RA.respond_to?(:m), RB.m, RC.respond_to?(:m)
module RD; undef_method :m; end
p RA.respond_to?(:m), RB.respond_to?(:m)
def chk(k) = k.respond_to?(:m)
p chk(RA), chk(RB)
begin; RA.m; rescue NoMethodError => e; puts e.message; end
module SD; def sm = 2; end
class SA; extend SD; end
def chk2(k) = k.respond_to?(:sm)
p chk2(SA)
module SD; remove_method :sm; end
p chk2(SA)
