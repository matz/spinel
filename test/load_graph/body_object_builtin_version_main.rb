# Method-body definers (define_method, def, attr_*, remove_method, undef_method)
# targeting Object's public builtins (tap, then, yield_self, dup, itself, nil?,
# equal?, is_a?, ...) treat Object's builtin as version 0 (VK_BUILTIN).

install_now = ARGV[0] != "skip"

# 1. Exact pattern from former test/reject/define_method_late_replaces_builtin.rb
class R
  def self.install! = define_method(:tap) { 42 }
end

# 2. tap: literal block, &proc, &nil, blockless LocalJumpError, respond_to?/method_defined?
class TapR
  attr_reader :v
  def initialize(v); @v = v; end
  def self.install!
    define_method(:tap) { :custom_tap }
  end
end

# 3. then & yield_self: literal block, &proc, blockless Enumerator, bare yield_self
class ThenR
  attr_reader :v
  def initialize(v); @v = v; end
  def self.install!
    define_method(:then) { :custom_then }
    define_method(:yield_self) { :custom_ys }
  end
  def bare_ys_v
    a = yield_self.to_a
    a[0].v
  end
end

# 4. Other Object public builtins: dup, itself, nil?, equal?, is_a?
class UtilR
  attr_reader :v
  def initialize(v); @v = v; end
  def self.install!
    define_method(:dup) { :custom_dup }
    define_method(:itself) { :custom_itself }
    define_method(:nil?) { true }
    define_method(:equal?) { |_other| true }
    define_method(:is_a?) { |_k| false }
  end
end

# 5. Inherited class method defining an Object builtin on a subclass
class InhBase
  def self.override_itself!
    define_method(:itself) { :sub_itself }
  end
end
class InhSub < InhBase
  attr_reader :tag
  def initialize(t); @tag = t; end
end

# 6. Parent already defines dup -> VK_SUPER calls Parent#dup, not Object#dup
class ParDup
  def dup = :par_dup
end
class ChildDup < ParDup
  def self.install!
    define_method(:dup) { :child_dup }
  end
end

# 7. Polymorphic receiver with Object builtin versioned on one class
class PolyR
  def self.install!
    define_method(:dup) { :poly_dup }
  end
end

# 8. Yielding replacement of tap via class_eval { def tap; yield(99); ... }
class YieldTapR
  def self.install!
    YieldTapR.class_eval { def tap; yield(99); :custom_yield_tap; end }
  end
end

# 9. attr_reader targeting an Object builtin name inside a method body
class AttrDupR
  def initialize(v); @dup = v; end
  def self.install!
    attr_reader :dup
  end
end

# 10. remove_method restores Object#dup; undef_method hides Object#dup
class RmUndefR
  attr_reader :v
  def initialize(v); @v = v; end
  def dup = :own_dup
  def self.rm_dup = remove_method(:dup)
  def self.um_dup = undef_method(:dup)
end

# --- Scenario 1 ---
p [:r_before, R.new.tap { }.class]
R.install! if install_now
p [:r_after, (R.new.tap rescue $!.class)]

# --- Scenario 2 ---
t = TapR.new(10)
seen = []
p [:tap_lit_before, t.tap { |x| seen << x.v }.v, seen]
pr = proc { |x| seen << (x.v + 1) }
p [:tap_proc_before, t.tap(&pr).v, seen]
nil_blk = nil
p [:tap_nil_before, (t.tap(&nil_blk) rescue [$!.class, $!.message])]
p [:tap_noblk_before, (t.tap rescue [$!.class, $!.message])]
p [:tap_intro_before, t.respond_to?(:tap), TapR.method_defined?(:tap), TapR.method_defined?(:tap, false)]
TapR.install! if install_now
p [:tap_after_lit, t.tap { |x| x }.class]
p [:tap_after_noblk, (t.tap rescue $!.class)]
p [:tap_intro_after, t.respond_to?(:tap), TapR.method_defined?(:tap), TapR.method_defined?(:tap, false)]

# --- Scenario 3 ---
tr = ThenR.new(7)
p [:then_lit_before, tr.then { |x| x.v * 2 }]
pr2 = proc { |x| x.v * 3 }
p [:then_proc_before, tr.then(&pr2)]
a = tr.then.to_a
p [:then_enum_before, a.size, a[0].v]
p [:ys_bare_before, tr.bare_ys_v]
ThenR.install! if install_now
p [:then_after_lit, tr.then { |x| x.v * 2 }]
p [:then_after_noblk, tr.then.class]
p [:ys_after, tr.yield_self.class]

# --- Scenario 4 ---
u1 = UtilR.new(11)
u2 = UtilR.new(22)
p [:util_before, u1.dup.v, u1.itself.v, u1.nil?, u1.equal?(u1), u1.equal?(u2), u1.is_a?(UtilR)]
UtilR.install! if install_now
p [:util_after, u1.dup.class, u1.itself.class, u1.nil?, u1.equal?(u2), u1.is_a?(UtilR)]

# --- Scenario 5 ---
ib = InhBase.new
is = InhSub.new(:ok)
p [:inh_before, ib.itself.class, is.itself.tag]
InhSub.override_itself! if install_now
p [:inh_after, ib.itself.class, is.itself.class]

# --- Scenario 6 ---
cd = ChildDup.new
p [:par_before, cd.dup]
ChildDup.install! if install_now
p [:par_after, cd.dup]

# --- Scenario 7 ---
arr = [PolyR.new, "hi"]
p [:poly_before, arr.map { |x| x.dup.class }]
PolyR.install! if install_now
p [:poly_after, arr.map { |x| x.dup.class }]

# --- Scenario 8 ---
y = YieldTapR.new
ys1 = []
p [:ytap_before, y.tap { |x| ys1 << x.class }.class, ys1]
YieldTapR.install! if install_now
ys2 = []
p [:ytap_after, y.tap { |x| ys2 << x.class }.class, ys2]

# --- Scenario 9 ---
ad = AttrDupR.new(:ivar_dup)
p [:attr_before, ad.dup.class]
AttrDupR.install! if install_now
p [:attr_after, ad.dup.class]

# --- Scenario 10 ---
ru = RmUndefR.new(33)
p [:ru_init, ru.dup, ru.respond_to?(:dup), RmUndefR.method_defined?(:dup, false)]
RmUndefR.rm_dup
d = ru.dup
p [:ru_after_rm, d.class, d.v, ru.respond_to?(:dup), RmUndefR.method_defined?(:dup), RmUndefR.method_defined?(:dup, false)]
RmUndefR.um_dup
p [:ru_after_um, (ru.dup rescue $!.class), ru.respond_to?(:dup), RmUndefR.method_defined?(:dup)]
