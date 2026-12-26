# A super whose parent method was taken away by undef_method raises
# NoMethodError when the method runs after the undef, though the def
# that holds the super came before the undef.
class P; def m = "pm"; end
class C < P; def m = "cm+" + super; end
class C2 < P; def m = "c2+" + super(); end
p((C.new.m rescue :before))
class P; undef_method :m; end
p((C.new.m rescue :gone))
p((C2.new.m rescue :gone))

# a method called only after the undef
class G; def n = "gn"; end
class Q < G; def n = "qn+" + super; end
class R < Q; def n = "rn+" + super; end
class Q; undef n; end
p((R.new.n rescue :gone))
p G.new.n

# the receiver and the arguments of the super still run first
class A; def k(x) = "ak#{x}"; end
class B < A; def k(x) = "bk+" + super(x.tap { puts "arg" }); end
class A; undef_method :k; end
p((B.new.k(1) rescue :gone))

# a later def of the name gives the method back
class D < A; def k(x) = "dk+" + super; end
class A; def k(x) = "back#{x}"; end
p D.new.k(2)

# a parent method from a reopened Exception, Object or an included module
class Exception; def zig = :zig; end
class M1 < StandardError; end
class M2 < M1; def zig = [:m2, (super rescue :gone)]; end
class M1; undef_method :zig; end
p M2.new.zig
class Object; def zed = :obj; end
class L1; end
class L2 < L1; def zed = [:l2, (super rescue :gone)]; end
class L1; undef zed; end
p L2.new.zed
module Mx; def zap = :mx; end
class K1; include Mx; end
class K2 < K1; def zap = [:k2, (super rescue :gone)]; end
class K1; undef zap; end
p K2.new.zap
