# Version cells, visibility words, and reflection queries stay accurate when
# method_missing or respond_to_missing? is defined.

# 1. Body private/protected on a class with method_missing + respond_to_missing?
class A
  def m = :m
  def p_m = :p_m
  def method_missing(n, *a) = [:mm, n, a]
  def respond_to_missing?(n, inc = false) = n == :ghost || n == :m
  def call_other(o) = [o.p_m, o.m]
  def check_defined = [defined?(self.ghost), defined?(self.unknown_sym)]
  def self.hide
    private :m
    protected :p_m
  end
end

a1 = A.new
a2 = A.new
p [:a_before, a1.m, a1.p_m, a1.respond_to?(:m), a1.respond_to?(:p_m),
   a1.check_defined, A.method_defined?(:ghost),
   A.public_method_defined?(:m), A.private_method_defined?(:m), A.protected_method_defined?(:p_m)]
A.hide
p [:a_after, a1.m, a1.p_m, a1.call_other(a2),
   a1.respond_to?(:m), a1.respond_to?(:m, true),
   a1.respond_to?(:p_m), a1.respond_to?(:p_m, true),
   a1.respond_to?(:ghost),
   A.public_method_defined?(:m), A.private_method_defined?(:m), A.protected_method_defined?(:p_m),
   A.public_instance_methods(false).sort, A.private_instance_methods(false).sort, A.protected_instance_methods(false).sort]

# 2. Class-side method_missing + respond_to_missing? + body private_class_method + body def self.f
class B
  def self.cm = :cm
  def self.method_missing(n, *a) = [:cmm, n, a]
  def self.respond_to_missing?(n, inc = false) = n == :cghost
  def self.mutate
    private_class_method :cm
    def self.late_cm = :late_cm
  end
  def self.add_dsm
    define_singleton_method(:late_dsm) { :late_dsm }
  end
end

def call_b_cm = B.cm

p [:b_before, B.cm, call_b_cm, B.late_dsm, B.respond_to?(:cm), B.respond_to?(:late_cm), B.respond_to?(:late_dsm), B.respond_to?(:cghost),
   B.singleton_methods(false).include?(:cm), B.singleton_methods(false).include?(:late_cm), B.singleton_methods(false).include?(:late_dsm)]
B.mutate
B.add_dsm
p [:b_after, B.cm, call_b_cm, B.late_cm, B.late_dsm, B.respond_to?(:cm), B.respond_to?(:cm, true),
   B.respond_to?(:late_cm), B.respond_to?(:late_dsm), B.respond_to?(:cghost),
   B.singleton_methods(false).include?(:cm), B.singleton_methods(false).include?(:late_cm), B.singleton_methods(false).include?(:late_dsm)]

# 3. Body define_method, attr_reader, alias, remove_method, undef_method with method_missing + respond_to_missing?
class C
  def orig = :orig
  def rm = :rm
  def um = :um
  def method_missing(n, *a) = [:c_mm, n]
  def respond_to_missing?(n, inc = false) = n == :virt
  def initialize
    @ar = :ar_val
  end
  def self.setup
    define_method(:dm) { :dm_val }
    attr_reader :ar
    alias al orig
    remove_method :rm
    undef_method :um
  end
end

def probe_c(c)
  [c.dm, c.ar, c.al, c.rm, c.um, c.virt,
   c.respond_to?(:dm), c.respond_to?(:ar), c.respond_to?(:al),
   c.respond_to?(:rm), c.respond_to?(:um), c.respond_to?(:virt),
   C.method_defined?(:dm), C.method_defined?(:rm), C.method_defined?(:um)]
end

c = C.new
p [:c_before, probe_c(c)]
C.setup
p [:c_after, probe_c(c)]

# 4. Prepended module with dynamic body visibility word + class method_missing
module PM
  def pm = :pm_val
  def self.hide_pm = private(:pm)
end

class D
  prepend PM
  def pm = :d_val
  def method_missing(n, *a) = [:d_mm, n]
end

d = D.new
p [:d_before, d.pm, d.respond_to?(:pm)]
PM.hide_pm
p [:d_after, d.pm, d.respond_to?(:pm), d.respond_to?(:pm, true)]

# 5. Unrelated class with method_missing does not affect Plain, and polymorphic Sub#method_missing still fires
class Base
  def bm = :base_m
  def self.hide_base = private(:bm)
end

class Sub < Base
  def method_missing(n, *a) = [:sub_mm, n]
end

class Plain
  def self.add
    def late_p = :late_p
  end
end

x = (rand < 2 ? Sub.new : Base.new)
pl = Plain.new
p [:poly_before, x.bm, pl.respond_to?(:late_p), Plain.method_defined?(:late_p)]
Base.hide_base
Plain.add
p [:poly_after, x.bm, pl.late_p, pl.respond_to?(:late_p), Plain.method_defined?(:late_p)]

# 6. Shared prepended layer on Base2 with descendant Sub2#method_missing
module PM2
  def pm2 = :pm2_val
  def self.hide_pm2 = private(:pm2)
end

class Base2
  prepend PM2
  def pm2 = :base2_val
end

class Sub2 < Base2
  def method_missing(n, *a) = [:sub2_mm, n]
end

b2 = Base2.new
s2 = Sub2.new
p [:sub2_before, b2.pm2, s2.pm2]
PM2.hide_pm2
b2_after = begin; b2.pm2; rescue NoMethodError; :no_method; end
p [:sub2_after, b2_after, s2.pm2]

# 7. Static private_class_method :new and multi-version statically private class method
class PrivNew
  private_class_method :new
  def self.method_missing(n, *a) = [:pnew_mm, n, a]
end

class MultiPriv
  def self.cm3 = :v1
  private_class_method :cm3
  def self.cm3 = :v2
  private_class_method :cm3
  def self.method_missing(n, *a) = [:mp_mm, n]
end

p [:static_closed, PrivNew.new(42), MultiPriv.cm3]

# 8. Subclass body extend behind parent class method made private in body, with subclass self.method_missing
class D2
  def self.tok2 = :d2
  def self.hide2 = (private_class_method :tok2; nil)
end

module Tok2
  def tok2 = :ext2
end

class E2 < D2
  def self.arm2 = (extend Tok2; nil)
  def self.method_missing(n, *a) = [:e2_mm, n]
end

p [:e2_before, E2.tok2, D2.tok2]
D2.hide2
d2_hidden = begin; D2.tok2; rescue NoMethodError; :no_method; end
p [:e2_hidden, d2_hidden, E2.tok2]
E2.arm2
p [:e2_armed, E2.tok2]
