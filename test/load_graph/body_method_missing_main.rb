# Method-body `define_method(:method_missing)`, `define_singleton_method(:method_missing)`,
# `def method_missing`, and `def self.method_missing` take effect only when their
# enclosing method runs, via method version cells whose empty arm falls back to
# `BasicObject#method_missing` (or `super` when an ancestor defines `method_missing`).

class BasicDM
  def self.arm = define_method(:method_missing) { |n, *a| a.empty? ? "mm:#{n}" : "mm:#{n}:#{a.inspect}" }
end

class ClosureDM
  def self.arm(tag)
    define_method(:method_missing) { |n, *| "#{tag}:#{n}" }
  end
end

class BodyDefMM
  def self.arm
    def method_missing(n, *a)
      n == :handled ? "handled:#{a.inspect}" : super
    end
  end
end

class CsideDefMM
  def self.arm
    def self.method_missing(n, *a)
      "cmm:#{n}:#{a.inspect}"
    end
  end
end

class CsideDSM
  def self.arm = define_singleton_method(:method_missing) { |n, *a| "dsm:#{n}:#{a.inspect}" }
end

class ParentMM
  def method_missing(n, *a)
    "parent:#{n}:#{a.inspect}"
  end
end
class ChildOverParent < ParentMM
  def self.arm = define_method(:method_missing) { |n, *| "child:#{n}" }
end

class TwoLayerP
  def self.arm_p
    def method_missing(n, *)
      "p2:#{n}"
    end
  end
end
class TwoLayerC < TwoLayerP
  def self.arm_c
    def method_missing(n, *)
      "c2:#{n}"
    end
  end
end

class SuperParent
  def self.arm
    def method_missing(n, *a)
      "sp:#{n}:#{a.inspect}"
    end
  end
end
class SuperChild < SuperParent
  def greet(x) = super
end

class BareAndPriv
  private def secret = 1
  def call_bare = bare_missing
  def self.arm = define_method(:method_missing) { |n, *| "bp:#{n}" }
end

class MultiAndBlock
  def self.pick(flag)
    if flag
      define_method(:method_missing) { |n, *a, &b| b ? "v1:#{n}:#{b.call(a[0])}" : "v1:#{n}" }
    else
      define_method(:method_missing) { |n, *a, &b| b ? "v2:#{n}:#{b.call(a[0])}" : "v2:#{n}" }
    end
  end
end

class BodyFooAndMM
  def self.arm_mm = define_method(:method_missing) { |n, *| "mm:#{n}" }
  def self.arm_foo
    def foo = "real_foo"
  end
end

class PubDeclMM
  public :method_missing
  def self.arm
    def method_missing(n, *a) = "pubdecl:#{n}"
  end
end

class ProtDeclMM
  protected :method_missing
  def self.arm
    def method_missing(n, *a) = "protdecl:#{n}"
  end
end

def call_foo_safe(o)
  o.foo
rescue NoMethodError => e
  [:err, e.class, e.name, e.args, e.message]
end

def check_refl(o)
  [
    BasicDM.public_method_defined?(:method_missing),
    BasicDM.private_method_defined?(:method_missing),
    BasicDM.private_method_defined?(:method_missing, false),
    BasicDM.method_defined?(:method_missing),
    BasicDM.method_defined?(:method_missing, false),
    BasicDM.instance_methods(false).include?(:method_missing),
    o.respond_to?(:method_missing),
    o.respond_to?(:method_missing, true)
  ]
end

# 1. BasicDM: missing calls, kwargs, send errors, reflection, direct call
b = BasicDM.new
p [:dm_refl_before, check_refl(b)]
p [:dm_foo_before, call_foo_safe(b)]
begin; b.baz(1, k: 2); rescue NoMethodError => e; p [:dm_kw_before, e.name, e.args, e.message]; end
begin; b.method_missing(:foo); rescue NoMethodError => e; p [:dm_dir_before, e.class, e.message]; end
begin; b.send(:method_missing); rescue ArgumentError => e; p [:dm_zero, e.class, e.message]; end
begin; b.send(:method_missing, 123); rescue ArgumentError => e; p [:dm_bad, e.class, e.message]; end
BasicDM.arm
p [:dm_refl_after, check_refl(b)]
p [:dm_foo_after, call_foo_safe(b), b.baz(1, k: 2), b.method_missing(:direct), b.send(:hello, 42)]

# 2. ClosureDM: re-arming updates captured tag
cl = ClosureDM.new
begin; cl.hi; rescue NoMethodError => e; p [:cl_before, e.class, e.name]; end
ClosureDM.arm("t1")
p [:cl_t1, cl.hi]
ClosureDM.arm("t2")
p [:cl_t2, cl.hi]

# 3. BodyDefMM: body def method_missing with super into BasicObject#method_missing
bd = BodyDefMM.new
begin; bd.handled(7); rescue NoMethodError => e; p [:bd_before, e.class, e.name, e.args, e.message]; end
BodyDefMM.arm
p [:bd_handled, bd.handled(7)]
begin; bd.other(8); rescue NoMethodError => e; p [:bd_super, e.class, e.name, e.args, e.message]; end

# 4. Class-side def self.method_missing & define_singleton_method
begin; CsideDefMM.ping(1); rescue NoMethodError => e; p [:cs_before, e.class, e.name, e.args, e.message]; end
begin; CsideDefMM.method_missing(:ping); rescue NoMethodError => e; p [:cs_dir_before, e.class, e.message]; end
CsideDefMM.arm
p [:cs_after, CsideDefMM.ping(1), CsideDefMM.method_missing(:direct)]

begin; CsideDSM.pong(2); rescue NoMethodError => e; p [:dsm_before, e.class, e.name, e.args, e.message]; end
CsideDSM.arm
p [:dsm_after, CsideDSM.pong(2)]

# 5. Subclass over parent method_missing, and two body-versioned layers
cp = ChildOverParent.new
p [:cop_before, cp.x(3)]
ChildOverParent.arm
p [:cop_after, cp.x(3)]

tl = TwoLayerC.new
begin; tl.go; rescue NoMethodError => e; p [:tl_0, e.class, e.message]; end
TwoLayerP.arm_p
p [:tl_1, tl.go]
TwoLayerC.arm_c
p [:tl_2, tl.go]

# 6. Subclass super reaching parent's body method_missing
sc = SuperChild.new
begin; sc.greet(5); rescue NoMethodError => e; p [:sc_before, e.class, e.name, e.args, e.message]; end
SuperParent.arm
p [:sc_after, sc.greet(5)]

# 7. Bare vcall (NameError) and private-method error wording
bp = BareAndPriv.new
begin; bp.call_bare; rescue NameError => e; p [:bp_vcall_before, e.class, e.name, e.message]; end
begin; bp.secret; rescue NoMethodError => e; p [:bp_priv_before, e.class, e.message]; end
BareAndPriv.arm
p [:bp_after, bp.call_bare, bp.secret]

# 8. Multi-version body define_method(:method_missing) with block forwarding
mb = MultiAndBlock.new
begin; mb.calc(3) { |x| x * 10 }; rescue NoMethodError => e; p [:mb_before, e.class, e.name, e.args]; end
MultiAndBlock.pick(true)
p [:mb_v1, mb.calc(3) { |x| x * 10 }, mb.calc(3)]
MultiAndBlock.pick(false)
p [:mb_v2, mb.calc(3) { |x| x * 10 }]

# 9. Body def foo + body define_method(:method_missing) on the same class
bf = BodyFooAndMM.new
p [:bf_0, call_foo_safe(bf)]
BodyFooAndMM.arm_mm
p [:bf_1, call_foo_safe(bf)]
BodyFooAndMM.arm_foo
p [:bf_2, call_foo_safe(bf)]

# 10. public/protected :method_missing declaration preserved before body def runs
pd = PubDeclMM.new
p [:pubdecl_before,
   PubDeclMM.public_method_defined?(:method_missing),
   PubDeclMM.public_method_defined?(:method_missing, false),
   PubDeclMM.private_method_defined?(:method_missing),
   pd.respond_to?(:method_missing),
   pd.respond_to?(:method_missing, true)]
begin; pd.method_missing(:foo); rescue NoMethodError => e; p [:pubdecl_dir_before, e.class, e.message]; end
PubDeclMM.arm
p [:pubdecl_after, pd.respond_to?(:method_missing), pd.method_missing(:foo)]

pr = ProtDeclMM.new
p [:protdecl_before,
   ProtDeclMM.protected_method_defined?(:method_missing),
   ProtDeclMM.protected_method_defined?(:method_missing, false),
   ProtDeclMM.public_method_defined?(:method_missing),
   pr.respond_to?(:method_missing),
   pr.respond_to?(:method_missing, true)]
begin; pr.method_missing(:bar); rescue NoMethodError => e; p [:protdecl_dir_before, e.class, e.message]; end
ProtDeclMM.arm
p [:protdecl_after, pr.method_missing(:bar)]
