# A super into the copy of `include M if cond` in a class body goes through
# the include's guard: where the include has not run, the super reaches what
# stood behind it (the superclass's method), as in CRuby. Each shape twice,
# the condition false and true.
module M; def m = [:m, super]; end
class B; def m = :b; end

class K1 < B
  include M if ARGV.size > 3
  def m = [:k1, super]
end
class K2 < B
  include M if ARGV.empty?
  def m = [:k2, super]
end
p K1.new.m, K2.new.m

# the class's own def before the include
class K3 < B
  def m = [:k3, super]
  include M if ARGV.size > 3
end
class K4 < B
  def m = [:k4, super]
  include M if ARGV.empty?
end
p K3.new.m, K4.new.m

# an include in a reopening under a condition
class K5 < B; def m = [:k5, super]; end
if ARGV.size > 3
  class K5; include M; end
end
class K6 < B; def m = [:k6, super]; end
if ARGV.empty?
  class K6; include M; end
end
p K5.new.m, K6.new.m

# define_method, aliases, zsuper with an argument and a block
module MX; def x(v, &b) = [:mx, v, super, b&.call]; end
class BX; def x(v) = [:bx, v, block_given?]; def d = :bd; end
module MD; def d = [:md, super]; end
class K7 < BX
  include MX if ARGV.size > 3
  include MD if ARGV.size > 3
  def x(v) = [:k7, super]
  define_method(:d) { [:k7d, super()] }
  alias_method :ax, :x
end
class K8 < BX
  include MX if ARGV.empty?
  include MD if ARGV.empty?
  def x(v) = [:k8, super]
  define_method(:d) { [:k8d, super()] }
  alias_method :ax, :x
end
p K7.new.x(1) { 9 }, K7.new.ax(2) { 8 }, K7.new.d
p K8.new.x(1) { 9 }, K8.new.ax(2) { 8 }, K8.new.d

# a later module's super into the guarded copy, and a subclass's
module M2; def m = [:m2, super]; end
class K9 < B; include M if ARGV.size > 3; include M2; end
class S9 < K9; def m = [:s9, super]; end
class K10 < B; include M if ARGV.empty?; include M2; end
class S10 < K10; def m = [:s10, super]; end
p K9.new.m, S9.new.m, K10.new.m, S10.new.m

# method_missing's super
module MM; def method_missing(n, *a) = n == :zz ? :mm : super; end
class K11
  include MM if ARGV.size > 3
  def method_missing(n, *a) = n == :zz ? [:k11, (super rescue $!.class)] : super
end
class K12
  include MM if ARGV.empty?
  def method_missing(n, *a) = n == :zz ? [:k12, (super rescue $!.class)] : super
end
p K11.new.zz, K12.new.zz

# the super's other readers read the guard too: super_method, its call and
# an UnboundMethod's, and defined?(super), also where nothing stands behind
# the copy (nil) or only a builtin's method does
module MS; def m = [:ms, super]; end
class K13 < B; def m = [:k13, super]; include MS if ARGV.size > 3; end
class K14 < B; def m = [:k14, super]; include MS if ARGV.empty?; end
s13 = K13.new.method(:m).super_method
p s13.owner, s13.call, K13.instance_method(:m).super_method.owner
s14 = K14.new.method(:m).super_method
p s14.owner, s14.call, K14.instance_method(:m).super_method.owner
module MN; def n = :mn; end
class K15; def n = [defined?(super), (super rescue :none)]; include MN if ARGV.size > 3; end
class K16; def n = [defined?(super), (super rescue :none)]; include MN if ARGV.empty?; end
p K15.new.n, K15.new.method(:n).super_method&.owner
p K16.new.n, K16.new.method(:n).super_method&.owner
class C17; include MN if ARGV.size > 3; end
class S17 < C17; def n = defined?(super); end
class C18; include MN if ARGV.empty?; end
class S18 < C18; def n = defined?(super); end
p S17.new.n, S17.new.method(:n).super_method&.owner, S18.new.n, S18.new.method(:n).super_method&.owner
module MT; def to_s = "mt"; end
class K19; def to_s = [defined?(super), super.start_with?("#<K19")]; include MT if ARGV.size > 3; end
class K20; def to_s = [defined?(super), super]; include MT if ARGV.empty?; end
p K19.new.to_s, K20.new.to_s

# a zsuper of a method with keywords passes them through the guard
module MK; def k(a, k: 1) = [:mk, a, k]; end
class BK; def k(a, k: 2) = [:bk, a, k]; end
class K21 < BK; def k(a, k: 3) = super; include MK if ARGV.size > 3; end
class K22 < BK; def k(a, k: 3) = super; include MK if ARGV.empty?; end
p K21.new.k(5, k: 6), K22.new.k(5, k: 6), K21.new.k(7), K22.new.k(7)

# an include between two defs of the name: the second def's super reaches
# the copy once the include has run, the first's the superclass's
class K23 < B; def m = [:k23, super]; end
p K23.new.m
class K23; include M; end
class K23; def m = [:k23b, super]; end
p K23.new.m

# super_method of a Method of a conditional prepend's entry: the method
# after the arm the Method is of, its call typed from those arms, and past
# the class's own def the def's own super_method
module PS; def m = [:ps, super]; end
class BS; def m = :bs; end
class K24 < BS; def m = [:k24, super]; prepend PS if ARGV.size < 5; end
class K25 < BS; def m = [:k25, super]; prepend PS if ARGV.size > 5; end
s24 = K24.new.method(:m).super_method
p s24.owner, s24.name, s24.call
s25 = K25.new.method(:m).super_method
p s25.owner, s25.call, s25.super_method
module MS2; def m = [:ms2, super]; end
class K26 < BS
  def m = [:k26, super]
  include MS2 if ARGV.size < 3
  prepend PS if ARGV.size < 5
end
class K27 < BS
  def m = [:k27, super]
  include MS2 if ARGV.size > 3
  prepend PS if ARGV.size > 5
end
s26 = K26.new.method(:m).super_method
p s26.owner, s26.call, s26.super_method.owner, s26.super_method.call
s27 = K27.new.method(:m).super_method
p s27.owner, s27.call
module PA; def a(v = 1) = [:pa, super]; end
class BA; def a = :ba; end
class K28 < BA; def a(x = 2) = [:k28, x, super()]; prepend PA if ARGV.size < 3; end
class K29 < BA; def a(x = 2) = [:k29, x, super()]; prepend PA if ARGV.size > 3; end
t28 = K28.new.method(:a).super_method
p t28.owner, t28.arity, t28.name, t28.call, t28.unbind.owner
t29 = K29.new.method(:a).super_method
p t29.owner, t29.arity, t29.name, t29.call, t29.unbind.owner
module PN; def n = :pn; end
class BN; def n = :bn; end
class K30 < BN; def n = :k30; prepend PN if ARGV.size < 3; end
class K31 < BN; def n = :k31; prepend PN if ARGV.size > 3; end
u30 = K30.new.method(:n).super_method
u31 = K31.new.method(:n).super_method
p u30.owner, u30.call, u30.super_method&.owner, u31.owner, u31.call, u31.super_method
# a Method of a name only `include M if cond` brings, where a builtin's
# method answers until the include runs: its arity, name and call, and its
# super_method where the include did not run
module MT; def to_s = "mt"; end
class K32; include MT if ARGV.size < 3; end
class K33; include MT if ARGV.size > 3; end
v32 = K32.new.method(:to_s)
v33 = K33.new.method(:to_s)
p v32.arity, v32.name, v32.call, v33.arity, v33.name, v33.call.start_with?("#<K33"), v33.super_method
