# Method-body remove_method, undef_method, and keyword `undef` update the
# target history's version cell at runtime, raising NameError when absent.

# 1. remove_method in a class method exposes superclass method (#10866 ex. 2)
class Base
  def m = "base"
  def hidden_super = "base_h"
  private :hidden_super
end

class Child < Base
  def m = "child"
  def hidden_super = "child_h"
  def only = "only"
  def self.reset_m = remove_method(:m)
  def self.reset_hidden = remove_method(:hidden_super)
  def self.reset_only = remove_method(:only)
  def self.kill_m = undef_method(:m)
end

def call_m(o)
  o.m
rescue NoMethodError
  :gone
end

c = Child.new
p [:step1_before, call_m(c), c.respond_to?(:m), Child.method_defined?(:m, false)]
Child.reset_m
p [:step1_after_rm, call_m(c), c.respond_to?(:m), Child.method_defined?(:m), Child.method_defined?(:m, false)]
p [:step1_priv_before, c.respond_to?(:hidden_super), c.respond_to?(:hidden_super, true)]
Child.reset_hidden
p [:step1_priv_after, c.respond_to?(:hidden_super), c.respond_to?(:hidden_super, true)]
Child.reset_only
p [:step1_only_after, (c.only rescue :only_gone), Child.method_defined?(:only, false)]
Child.kill_m
p [:step1_after_um, call_m(c), c.respond_to?(:m), Child.method_defined?(:m), Base.new.m]

# 2. Second remove_method / undef_method raises NameError with CRuby message
begin
  Child.reset_m
rescue NameError => e
  p [:rm_twice, e.class, e.message]
end
begin
  Child.kill_m
rescue NameError => e
  p [:um_twice, e.class, e.message]
end

# 3. Keyword `undef` targets lexical class in class/instance methods and class << self
class Lexical
  def inst = "L#inst"
  def self.inst = "L.inst"
  def kill_from_inst
    undef inst
  end
  class << self
    def cm = "L.cm"
    def kill_cm
      undef cm
    end
  end
end

l = Lexical.new
p [:lex_before, l.inst, Lexical.inst, Lexical.cm]
l.kill_from_inst
Lexical.kill_cm
p [:lex_after, (l.inst rescue :inst_gone), Lexical.inst, (Lexical.cm rescue :cm_gone)]

# 4. Re-defining after remove_method and undef_method, plus conditional remove_method
class CycleBase
  def v = "base"
end

class Cycle < CycleBase
  def v = "v1"
  def self.rm(go)
    remove_method(:v) if go
  end
  def self.um = undef_method(:v)
  def self.redef
    def v = "v2"
  end
end

def ask_v(o)
  o.v
rescue NoMethodError
  :gone
end

cy = Cycle.new
Cycle.rm(false)
p [:cycle_noop, ask_v(cy)]
Cycle.rm(true)
p [:cycle_rm, ask_v(cy)]
Cycle.redef
p [:cycle_redef1, ask_v(cy)]
Cycle.um
p [:cycle_um, ask_v(cy)]
Cycle.redef
p [:cycle_redef2, ask_v(cy)]

# 5. Multi-argument remove_method stops on first missing name (leaving earlier ones removed)
class Multi
  def a = 1
  def b = 2
  def self.rm_partial
    remove_method(:a, :missing, :b)
  end
end

begin
  Multi.rm_partial
rescue NameError => e
  p [:multi_err, e.class, e.message]
end
mo = Multi.new
p [:multi_after, (mo.a rescue :a_gone), mo.b]

# 6. Included module exposed by remove_method and alias preserved
module Mix
  def mix_m = "mix"
end

class WithMix
  include Mix
  def mix_m = "own"
  alias kept mix_m
  def self.rm = remove_method(:mix_m)
end

wm = WithMix.new
p [:mix_before, wm.mix_m, wm.kept]
WithMix.rm
p [:mix_after_rm, wm.mix_m, wm.kept]

# 7. Subclass observes parent's lexical `undef`
class ParentUndef
  def sub_m = "parent"
  def self.kill
    undef sub_m
  end
end

class SubUndef < ParentUndef
end

sm = SubUndef.new
p [:sub_before, sm.sub_m]
ParentUndef.kill
p [:sub_after_um, (sm.sub_m rescue :sm_gone)]

# 8. class << self remove_method and fallback to method_missing
class SclassStrip
  def self.gone = :orig
  def self.strip!
    class << self
      remove_method :gone
    end
  end
end

p [:sclass_before, SclassStrip.gone]
SclassStrip.strip!
p [:sclass_after, (SclassStrip.gone rescue :sclass_gone)]

class WithMM
  def rm_m = :orig_rm
  def um_m = :orig_um
  def method_missing(name, *args) = [:mm, name]
  def self.rm! = remove_method(:rm_m)
  def self.um! = undef_method(:um_m)
end

wmm = WithMM.new
p [:mm_before, wmm.rm_m, wmm.um_m]
WithMM.rm!
WithMM.um!
p [:mm_after, wmm.rm_m, wmm.um_m]
