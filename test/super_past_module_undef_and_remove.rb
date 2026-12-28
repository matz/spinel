# A super past an included or extended module whose method an undef_method or
# a remove_method took away: past an undef it raises, past a removal it runs
# the method behind the module. The module's method went on running.

module M0
  def bar = "M"
end
class A0
  def bar = "A"
end
class B0 < A0
  include M0
  def bar = "B" + super
end
def t0(o) = puts((o.bar rescue "gone"))
t0(B0.new)
module M0
  undef_method :bar
end
t0(B0.new)

module M1
  def bar = "M"
end
class A1
  def bar = "A"
end
class B1 < A1
  include M1
  def bar = "B" + super
end
def t1(o) = puts((o.bar rescue "gone"))
t1(B1.new)
module M1
  remove_method :bar
end
t1(B1.new)

module M2
  def bar = "M"
end
class B2
  include M2
  def bar = "B" + super
end
def t2(o) = puts((o.bar rescue "gone"))
t2(B2.new)
module M2
  undef_method :bar
end
t2(B2.new)

module M3
  def bar = "M"
end
class A3
  def bar = "A"
end
class B3 < A3
  include M3
  def bar = "B" + super
end
module M3
  undef_method :bar
end
puts((B3.new.bar rescue "gone"))

module M4
end
class A4
  def bar = "A"
end
class B4 < A4
  include M4
  def bar = "B" + super
end
def t4(o) = puts((o.bar rescue "gone"))
t4(B4.new)
module M4
  def bar = "M"
  undef_method :bar
end
t4(B4.new)

module M5; def bar = "M"; end
class A5; def bar = "A"; end
class B5 < A5; include M5; def bar = "B" + super; end
class C5 < B5; def bar = "C" + super; end
def t5(o) = puts((o.bar rescue "gone #{$!.class}"))

t5(B5.new); t5(C5.new)
module M5; undef_method :bar; end
t5(B5.new); t5(C5.new)
module M5; def bar = 'M2'; end
t5(B5.new); t5(C5.new)
module M5; remove_method :bar; end
t5(B5.new); t5(C5.new)

module N6; def bar = "N"; end
module M6; include N6; def bar = "M" + super; end
class A6; def bar = "A"; end
class B6 < A6; include M6; def bar = "B" + super; end
def t6(o) = puts((o.bar rescue "gone #{$!.class}"))

t6(B6.new)
module N6; undef_method :bar; end
t6(B6.new)
module M6; remove_method :bar; end
t6(B6.new)

module M7; def bar = "M"; end
class B7
  extend M7
  def self.bar = "B" + super
end
def t7 = puts((B7.bar rescue "gone"))
t7
module M7; undef_method :bar; end
t7

module M8; def bar = "M"; end
class B8
  include M8
  def bar = "B" + super
  def method_missing(n, *a) = "mm #{n}"
end
def t8(o) = puts((o.bar rescue "gone #{$!.class}"))

t8(B8.new)
module M8; undef_method :bar; end
t8(B8.new)

module M9; def bar = "M"; end
module N9; def bar = "N" + super; end
class A9; def bar = "A"; end
class B9 < A9; include M9; include N9; def bar = "B" + super; end
def t9(o) = puts((o.bar rescue "gone #{$!.class}"))

t9(B9.new)
module N9; remove_method :bar; end
t9(B9.new)
module N9; def bar = "N2" + super; end
module M9; undef bar; end
t9(B9.new)

module M10; def baz = "M"; end
class A10; def baz = "A"; end
class B10 < A10; include M10; def baz = "B" + super; end
sm10 = B10.new.method(:baz).super_method
puts sm10.call
module M10; remove_method :baz; end
puts B10.new.method(:baz).super_method.call
puts sm10.owner

module M11; def initialize(x); @x = "M#{x}"; end; end
class A11; def initialize(x); @x = "A#{x}"; end; attr_reader :x; end
class B11 < A11; include M11; def initialize(x) = super; end
def t11 = puts((B11.new(1).x rescue "gone"))
t11
module M11; remove_method :initialize; end
t11

module M12; def bar(k: 1, **o) = "M#{k}#{o}"; end
class A12; def bar(k: 2, **o) = "A#{k}#{o}"; end
class B12 < A12; include M12; def bar(k: 3, **o) = "B" + super; end
def t12(o) = puts((o.bar(z: 1) rescue "gone"))
t12(B12.new)
module M12; remove_method :bar; end
t12(B12.new)

module N13; def bar = "N"; end
module M13; include N13; def bar = "M" + super; end
class B13; include M13; end
def t13(o) = puts((o.bar rescue "gone"))
t13(B13.new)
module N13; remove_method :bar; end
t13(B13.new)

# a nested module's undef does not reach past the def of the module nearer
module L14; def bar = "L"; end
module N14; include L14; def bar = "N"; end
module M14; include N14; end
class B14; include M14; def bar = "B" + super; end
def t14(o) = puts((o.bar rescue "gone"))
t14(B14.new)
module L14; undef_method :bar; end
t14(B14.new)
module M14; def bar = "M"; end
t14(B14.new)
module M14; remove_method :bar; end
t14(B14.new)

# a removal between two defs of the module
module M15; def bar = "M"; end
class A15; def bar = "A"; end
class B15 < A15; include M15; def bar = "B" + super; end
def t15(o) = puts((o.bar rescue "gone"))
t15(B15.new)
module M15; remove_method :bar; end
t15(B15.new)
module M15; def bar = "M2"; end
t15(B15.new)

# past an undef, a subclass's own method_missing; the error is the super's
module M16; def bar(x) = "M#{x}"; end
class B16; include M16; def bar(x) = "B" + super; end
class C16 < B16; def method_missing(n, *a) = "mm#{n}#{a}"; end
def t16(o) = puts((o.bar(4) rescue $!.message))
t16(B16.new); t16(C16.new)
module M16; undef_method :bar; end
t16(B16.new); t16(C16.new)

# supers that take a block, or pass on `...`, ahead of the change
module M17; def each_bar = "M#{yield}"; end
class B17; include M17; def each_bar = "B#{yield}" + super; end
class C17 < B17; def each_bar = "C#{yield}" + super; end
def t17(o) = puts(o.each_bar { 1 })
t17(B17.new); t17(C17.new)
module M17; undef_method :each_bar; end

module M18; def yy = yield; end
class A18; def yy = 1; end
class B18 < A18; include M18; def yy; n = 0; super { n += 1 }; n; end; end
p B18.new.yy
module M18; remove_method :yy; end

module M19; def fwd(a, b = 4) = "M#{a}#{b}"; end
class B19; include M19; def fwd(...) = "B" + super(...); end
puts B19.new.fwd(1, 2)
module M19; undef_method :fwd; end

# a Method of the class's own method, on a receiver of either class, and a
# walk over its super_methods, ahead of the change
module M20; def mth = "M"; end
class A20; def mth = "A"; end
class B20 < A20; include M20; def mth = "B" + super; end
class C20 < B20; def mth = "C" + super; end
def t20(o) = puts(o.method(:mth).call, o.method(:mth).super_method.nil?)
t20(B20.new); t20(C20.new)
m20 = B20.new.method(:mth)
while m20; puts m20.owner; m20 = m20.super_method; end
module M20; undef_method :mth; end

# the module's alias of the method outlives it
module M21; def als = "M"; alias baz als; end
class B21; include M21; def als = "B" + super; def baz = "Bz" + super; end
def t21(o) = puts((o.baz rescue "gone"))
t21(B21.new)
module M21; remove_method :als; end
t21(B21.new)

# ...and one made back from it takes its place
module M22; def bak = "M"; alias old bak; remove_method :bak; alias_method :bak, :old; end
class B22; include M22; def bak = "B" + super; end
puts B22.new.bak

# behind the module: CRuby's own hook, a writer, a method made twice
module M23; def inherited(k); super; end; end
class A23; extend M23; def self.inherited(k); super; @n = (@n || 0) + 1; end; def self.n = @n; end
class B23 < A23; end
module M23; remove_method :inherited; end
class C23 < A23; end
p A23.n

module N24; attr_writer :wrt; end
module M24; include N24; def wrt=(v); @wrt = v; end; end
class B24; include M24; def wrt=(v); super; end; def v = @wrt; end
def t24(o) = (o.wrt = 5; p o.v)
t24(B24.new)
module M24; remove_method :wrt=; end
t24(B24.new)

module M25; def two = super; end
class A25; def two = "1"; end
class B25 < A25; include M25; def two = "B" + super; end
def t25(o) = puts(o.two)
t25(B25.new)
module M25; remove_method :two; end
t25(B25.new)
class A25; def two = "2"; end
t25(B25.new)

# an undef of a method the module does not have yet changes nothing
module M26; end
class A26; def nyt = "A"; end
class B26 < A26; include M26; def nyt = "B" + super; end
def t26(o) = puts((o.nyt rescue "gone"))
begin; module M26; undef_method :nyt; end; rescue NameError; end
t26(B26.new)
module M26; def nyt = "M"; end
t26(B26.new)

# a def of the module made twice, over a nested module's or beside an alias:
# each def runs until the removal
module N27; def dbl = "N"; end
module M27; include N27; def dbl = "M"; end
class B27; include M27; def dbl = "B" + super; end
def t27(o) = puts((o.dbl rescue "gone"))
t27(B27.new)
module M27; def dbl = "M2"; end
t27(B27.new)
module M27; remove_method :dbl; end
t27(B27.new)

module M28; def dba = "M"; alias old28 dba; end
class B28; include M28; def dba = "B" + super; end
def t28(o) = puts((o.dba rescue "gone"))
t28(B28.new)
module M28; def dba = "M2"; end
t28(B28.new)
module M28; remove_method :dba; end

# a boxed receiver's Method of a private module method behind a class's own
module M29; def prv = "M"; private :prv; end
class B29; include M29; def prv = "B" + super; end
class X29; def prv = "X"; end
def t29(o) = p(o.method(:prv).name, o.method(:prv).arity, o.method(:prv).call)
t29(B29.new); t29(X29.new)
module M29; undef_method :prv; end

# the undef of the nearer module, seen through a held Method
module N30; def hld = "N"; end
module M30; include N30; def hld = "M" + super; end
class B30; include M30; def hld = "B" + super; end
h30 = B30.new.method(:hld).super_method
puts h30.call
module M30; undef_method :hld; end
puts h30.call

# a Method taken at each step of a class that only includes the module
module M31; def stp = "M"; alias old31 stp; end
class V31; def stp = "V"; end
class U31; include M31; end
def t31(o) = puts((o.method(:stp).call rescue "gone"))
t31(V31.new); t31(U31.new)
module M31; remove_method :stp; end
t31(V31.new); t31(U31.new)

# with only a builtin's method behind the module's, super_method names the
# module's until the removal
module M32; def freeze = "M"; end
class B32; include M32; def freeze = "B" + super; end
def t32(o) = p(o.method(:freeze).super_method.nil?)
t32(B32.new)
m32 = B32.new.method(:freeze).super_method
p m32.owner
module M32; remove_method :freeze; end

# a module the superclass has already through another module stands behind
# that one: its undef does not stop the super
class Z33; end
def t33(o) = puts((o.nst rescue "none"))
t33(Z33.new)
module M33; def nst = "M"; end
module N33; include M33; end
class A33; extend N33; end
class B33 < A33; extend M33; def self.nst = "B" + super; end
module M33; undef_method :nst; end
module N33; def nst = "N"; end
puts((B33.nst rescue "gone"))
