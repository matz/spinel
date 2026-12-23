# An undef in a class above ends super: no reopening of Object or Exception behind it runs.
class Exception; def zork = :exc; end
class Object; def zed = :obj; end
class E1 < StandardError; undef zork; end
class E2 < E1; def zork(*) = [:e2, (super rescue $!.class)]; end
p E2.new.zork, E2.new.zork(1)
class F1; def zed = :f1; undef zed; end
class F2 < F1; def zed = [:f2, (super rescue $!.class)]; end
p F2.new.zed
class G1; def zork = :g1; end
class G2 < G1; undef zork; end
class G3 < G2; def zork = [:g3, (super() rescue $!.class)]; end
p G3.new.zork
module M; def zork = :m; end
class H1; include M; undef zork; end
class H2 < H1; def zork = [:h2, (super rescue $!.message[0, 30])]; end
p H2.new.zork
class I1; def zork = :i1; end
class I2 < I1; def zork = [:i2, (super rescue $!.class)]; end
p I2.new.zork
class I1; undef zork; end
p I2.new.zork
class I1; def zork = :again; end
p I2.new.zork
module N; def zork = :n; end
class J1; def zork = :j1; undef zork; end
class J2 < J1; include N; def zork = [:j2, super]; end
p J2.new.zork
# (an undef that runs after the call leaves the call its method)
class L1; end
class L2 < L1; def zed = [:l2, super]; end
p L2.new.zed
class L1; undef zed; end
class Exception; def zig = :zig; end
class M1 < StandardError; end
class M2 < M1; def zig(*) = [:m2, super]; end
p M2.new.zig
class M1; undef_method :zig; end
# An undef ends super ahead of the builtin's method too
class U1; undef freeze; undef inspect; undef ==; end
class U2 < U1
  def freeze = [:u2, (super rescue $!.class)]
  def inspect = (super rescue $!.class.name)
  def ==(o) = (super rescue $!.class)
end
p U2.new.freeze, U2.new.inspect, U2.new == 1
class X1 < StandardError; undef message; undef to_s; end
class X2 < X1
  def message = [:x2, (super rescue $!.class)]
  def to_s = (super rescue $!.class.name)
end
p X2.new("m").message, X2.new("m").to_s
# method_missing's super past an undef raises for the name the call missed
class Y1; undef method_missing; end
class Y2 < Y1
  def method_missing(n, *a) = n == :yy ? 1 : super
end
p Y2.new.yy
begin
  Y2.new.zzz
rescue NoMethodError => e
  p e.name
end
# a module prepended to the class that undefines the name is ahead of the undef
module Restored; def probe = :restored; end
class Z0; def probe = :obj; end
class Z1 < Z0; undef probe; end
class Z2 < Z1
  def probe = super
  def try = (probe rescue :missing)
end
p Z2.new.try
class Z1; prepend Restored; end
p Z2.new.try
# a super that runs ahead of the undef reaches the method behind, a prepend to follow or not
module Restored2; def probe = :restored; end
class W0; def probe = :base; end
class W1 < W0; end
class W2 < W1
  def probe = super
end
def invoke(x) = x.probe
p invoke(W2.new)
class W1; undef probe; end
class W1; prepend Restored2; end
p invoke(W2.new)
