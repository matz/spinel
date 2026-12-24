# the nearest class with a method_missing decides for an exception, above one that has a super or comes from a module
class Base < StandardError; def method_missing(n, *a) = super; end
class Own < Base; def method_missing(n, *a) = [:own, n, a]; end
module Hk; def method_missing(n, *a) = [:mod, n, a]; end
class WithMod < StandardError; include Hk; end
class SubMod < WithMod; def method_missing(n, *a) = [:sub, n, a]; end
class Plain < StandardError; end
class IOError; def method_missing(n, *a) = [:io, n, a]; end
class Deep < EOFError; end
module Ns; class Deep < IndexError; private def method_missing(n, *a) = :ns; end; end
[Base, Own, SubMod, Plain, IOError, EOFError, Deep, Ns::Deep, IndexError].each do |c|
  begin; raise c, "m"
  rescue => e
    p [c, (e.zork(1, *[2, 3]) rescue [$!.class, $!.args]), (e.zed rescue :none)]
  end
end
