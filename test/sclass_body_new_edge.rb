# Root-anchored TypeError/ArgumentError, builtin raise, and custom constructors
# defined in another `class << K` reopening of the same receiver or superclass.

# 1. Lexical shadowing of TypeError and ArgumentError
class K1
  TypeError = ArgumentError
  ArgumentError = RuntimeError
  class << self
    p [:shadow_new, (begin; new; rescue => e; [e.class, e.message]; end)]
    p [:shadow_alloc, (begin; allocate; rescue => e; [e.class, e.message]; end)]
    p [:shadow_alloc_arg, (begin; allocate(1); rescue => e; [e.class, e.message]; end)]
  end
end

# 2. Custom self.raise on the singleton class does not intercept the builtin raise
class K2
  class << self
    def self.raise(*) = :nope
    p [:custom_raise_new, (begin; new; rescue => e; [e.class, e.message]; end)]
    p [:custom_raise_alloc, (begin; allocate; rescue => e; [e.class, e.message]; end)]
  end
end

# 3. Custom self.new defined in another `class << K` reopening
class K3; end
class << K3
  def self.new = :custom_new
end
class << K3
  p [:other_reopen_new, new]
end

# 4. Custom self.new in `class << self` inside an earlier reopening of K4
class K4
  class << self
    def self.new = :custom_self_new
  end
end
class K4
  class << self
    p [:other_self_reopen_new, new]
  end
end

# 5. Ordinary `def new` (K5.new) in an earlier `class << K5` still raises TypeError in another
class K5; end
class << K5
  def new = :k5_new
end
class << K5
  p [:k5_sclass_new, (begin; new; rescue TypeError => e; e.class; end)]
end
p [:k5_dot_new, K5.new]

# 6. Subclass inherits custom self.new from superclass's singleton class
class Base6; end
class Sub6 < Base6; end
class << Base6
  def self.new = :base6_sclass_new
end
class << Sub6
  p [:sub6_new, new]
end

# 7. Order-sensitivity: call before later reopening or earlier in same body raises TypeError
class Ord1; end
class << Ord1
  p [:ord1_before, (begin; new; rescue => e; [e.class, e.message]; end)]
end
class << Ord1
  def self.new = :ord1_later
end
class << Ord1
  p [:ord1_after, new]
end

class Ord2; end
class << Ord2
  p [:ord2_before, (begin; new; rescue => e; [e.class, e.message]; end)]
  def self.new = :ord2_mid
  p [:ord2_after, new]
end

class BaseOrd; end
class SubOrd < BaseOrd; end
class << SubOrd
  p [:subord_before, (begin; new; rescue => e; e.class; end)]
end
class << BaseOrd
  def self.new = :base_later
end
class << SubOrd
  p [:subord_after, new]
end

# 8. Qualified class identity (NsA::K vs NsB::K) and scoped local variables
module NsA
  class K; end
end
module NsB
  class K; end
end
class << NsA::K
  def self.new = :nsa
end
class << NsB::K
  p [:nsb_new, (begin; new; rescue => e; [e.class, e.message]; end)]
  p [:nsb_alloc, (begin; allocate; rescue => e; [e.class, e.message]; end)]
end
class << NsA::K
  p [:nsa_new, new]
  p [:nsa_alloc, (begin; allocate; rescue => e; [e.class, e.message]; end)]
end
module NsB
  class K
    class << self
      p [:nsb_self_new, (begin; new; rescue => e; e.class; end)]
    end
  end
end
module NsA
  class K
    class << self
      p [:nsa_self_new, new]
    end
  end
end

module MHookA
  def self.included(base)
    class << base
      def self.new = :hook_a
    end
    class << base
      p [:hook_a_new, new]
    end
  end
end
module MHookB
  def self.included(base)
    class << base
      p [:hook_b_new, (begin; new; rescue => e; e.class; end)]
    end
  end
end
class TargetA; include MHookA; end
class TargetB; include MHookB; end

# 9. Separate new and allocate tracking
class Sep1; end
class << Sep1
  def self.new = :sep1_new
end
class << Sep1
  p [:sep1_new, new]
  p [:sep1_alloc, (begin; allocate; rescue => e; [e.class, e.message]; end)]
  p [:sep1_alloc1, (begin; allocate(1); rescue => e; [e.class, e.message]; end)]
end

class Sep2
  class << self
    def self.allocate = :sep2_alloc
  end
  class << self
    p [:sep2_alloc, allocate]
    p [:sep2_new, (begin; new; rescue => e; [e.class, e.message]; end)]
  end
end

# 10. Parenthesized statement sequence and expression forms in call args
class Expr1; end
class << Expr1
  p [:paren, (def self.new = :p; new)]
end
class Expr2; end
class << Expr2
  p [:seq, (begin; new; rescue TypeError; :te; end), (def self.new = :p2; new)]
end
class Expr3; end
class << Expr3
  p [:if_expr, (if true; def self.new = :i; new; end)]
end
class Expr4; end
class << Expr4
  p [:case_expr, (case 1; when 1; def self.new = :c; new; end)]
end
class Expr5; end
class << Expr5
  if false
    def self.new = :dead
  else
    p [:else_branch, (begin; new; rescue TypeError; :te; end)]
  end
end

# 11. def self.new in begin/rescue before raise, visible in rescue and ensure
class Res1; end
class << Res1
  begin
    def self.new = :custom
    raise "boom"
  rescue
    p [:in_rescue, new]
  ensure
    p [:in_ensure, new]
  end
end
class Res2; end
class << Res2
  begin
    raise "boom"
  rescue
    def self.new = :from_rescue
  ensure
    p [:ensure_from_rescue, new]
  end
end
class Res3; end
class << Res3
  begin
    raise "boom"
  rescue
    p [:rescue_none, (begin; new; rescue TypeError; :te; end)]
  ensure
    p [:ensure_none, (begin; new; rescue TypeError; :te; end)]
  end
end

# 12. Deferred-execution class << K inside def, lambda, and proc
class Def1; end
def run_def1_later
  class << Def1
    p [:in_def, new]
  end
end
def1_lam = -> {
  class << Def1
    p [:in_lambda, new]
  end
  nil
}
def1_proc = proc {
  class << Def1
    p [:in_proc, new]
  end
  nil
}
class << Def1
  def self.new = :later
end
run_def1_later
def1_lam.call
def1_proc.call

class Def2
  def self.open_later
    class << self
      p [:in_self_def, new]
    end
  end
  class << self
    def self.new = :self_later
  end
end
Def2.open_later

class Def3; end
def run_def3_never
  class << Def3
    p [:never_def, (begin; new; rescue TypeError; :te; end)]
  end
end
run_def3_never

class Def4; end
def run_def4_alloc
  class << Def4
    p [:in_def_alloc, allocate]
  end
end
class << Def4
  def self.allocate = :alloc_later
end
run_def4_alloc

# 13. unless else_clause defines self.new
class Unl1; end
class << Unl1
  unless true
    nil
  else
    def self.new = :unless_else
  end
  p [:unless_else_new, new]
end

# 14. Nested reopening of the same receiver refreshes given mask in execution order
class Nest1; end
class << Nest1
  p [:nest1_before, (begin; new; rescue TypeError; :te; end)]
  class << Nest1
    def self.new = :nested_custom
  end
  p [:nest1_after, new]
end

# 15. Repeatable loop body runs before and after def self.new
class LoopK; end
i = 0
while i < 2
  class << LoopK
    p [:loop_k, (begin; new; rescue TypeError; :missing; end)]
    def self.new = :custom
  end
  i += 1
end

# 16. Direct body `new` inside `def` before and after `def self.new` (and subclass)
class DirectK; end
def run_direct_k
  class << DirectK
    new
  end
end
p [:direct_before, (begin; run_direct_k; rescue TypeError; :before_te; end)]
class << DirectK
  def self.new = :direct_later
end
p [:direct_after, run_direct_k]

class DirectBase; end
class DirectSub < DirectBase; end
def run_direct_sub
  class << DirectSub
    new
  end
end
p [:direct_sub_before, (begin; run_direct_sub; rescue TypeError; :before_te; end)]
class << DirectBase
  def self.new = :direct_base_later
end
p [:direct_sub_after, run_direct_sub]

# 17. Conditional `def self.new` inside `class << K` (`if false`, `if true`, runtime flag, `&&`, `begin/rescue`)
class CondIn1; end
class << CondIn1
  if false
    def self.new = :nope
  end
  p [:cond_in_false, (begin; new; rescue TypeError; :te; end)]
end

class CondIn2; end
class << CondIn2
  if true
    def self.new = :cond_in_yes
  end
  p [:cond_in_true, new]
end

class CondIn3; end
def run_cond_in3(flag)
  $cond_in3_flag = flag
  class << CondIn3
    if $cond_in3_flag
      def self.new = :cond_in3_yes
    end
    begin; new; rescue TypeError; :te; end
  end
end
p [:cond_in3_f, run_cond_in3(false)]
p [:cond_in3_t, run_cond_in3(true)]
p [:cond_in3_after, run_cond_in3(false)]

class CondIn4; end
class << CondIn4
  false && (def self.new = :nope)
  p [:cond_in_and, (begin; new; rescue TypeError; :te; end)]
end

class CondIn5; end
class << CondIn5
  begin
    raise "boom"
    def self.new = :unreachable
  rescue
    p [:cond_in_rescue_before, (begin; new; rescue TypeError; :te; end)]
  ensure
    p [:cond_in_ensure_before, (begin; new; rescue TypeError; :te; end)]
  end
end

# 18. Conditional `class << K` before `def` or later `class << K`
class CondOut1; end
if false
  class << CondOut1
    def self.new = :nope
  end
end
def run_cond_out1
  class << CondOut1
    new
  end
end
p [:cond_out_def_false, (begin; run_cond_out1; rescue TypeError; :te; end)]

class CondOut2; end
if true
  class << CondOut2
    def self.new = :cond_out_yes
  end
end
def run_cond_out2
  class << CondOut2
    new
  end
end
p [:cond_out_def_true, run_cond_out2]

class CondOut3; end
if false
  class << CondOut3
    def self.new = :nope
  end
end
class << CondOut3
  p [:cond_out_top_false, (begin; new; rescue TypeError; :te; end)]
end

class CondOut4; end
def def_cond_out4
  class << CondOut4
    def self.new = :from_def
  end
end
class << CondOut4
  p [:cond_out_uncalled_def, (begin; new; rescue TypeError; :te; end)]
end
def_cond_out4
class << CondOut4
  p [:cond_out_called_def, new]
end

# 19. Nested `class << self` inside `class << K` with deferred call and conditional def
class NestSelf1; end
def run_nest_self1
  class << NestSelf1
    new
  end
end
p [:nest_self1_before, (begin; run_nest_self1; rescue TypeError; :te; end)]
class << NestSelf1
  class << self
    def new = :nest_self1_ok
  end
end
p [:nest_self1_after, run_nest_self1]

class NestSelf2; end
class << NestSelf2
  class << self
    if false
      def new = :nope
    end
  end
  p [:nest_self2_false, (begin; new; rescue TypeError; :te; end)]
end

# 20. Conditional include/extend/prepend, alias_method, alias, and define_method
# inside nested `class << self`
module NestSelfMInc
  def new = :from_m
end
class NestSelfInc; end
class << NestSelfInc
  class << self
    if false
      include NestSelfMInc
    end
  end
  p [:nest_self_inc_false, (begin; new; rescue TypeError; :te; end)]
end

class NestSelfExt; end
class << NestSelfExt
  class << self
    if false
      extend NestSelfMInc
    end
  end
  p [:nest_self_ext_false, (begin; new; rescue TypeError; :te; end)]
end

class NestSelfPrep; end
class << NestSelfPrep
  class << self
    if false
      prepend NestSelfMInc
    end
  end
  p [:nest_self_prep_false, (begin; new; rescue TypeError; :te; end)]
end

class NestSelfAM; end
$nest_self_am_flag = false
class << NestSelfAM
  class << self
    def foo = :from_am
    if $nest_self_am_flag
      alias_method :new, :foo
    end
  end
  p [:nest_self_am_false, (begin; new; rescue TypeError; :te; end)]
end
$nest_self_am_flag = true
class << NestSelfAM
  class << self
    if $nest_self_am_flag
      alias_method :new, :foo
    end
  end
  p [:nest_self_am_true, new]
end

class NestSelfAlFalse; end
class << NestSelfAlFalse
  class << self
    def foo = :from_al
    if false
      alias new foo
    end
  end
  p [:nest_self_al_false, (begin; new; rescue TypeError; :te; end)]
end

class NestSelfAlDyn; end
$nest_self_al_flag = false
class << NestSelfAlDyn
  class << self
    def foo = :from_al_dyn
    if $nest_self_al_flag
      alias new foo
    end
  end
  p [:nest_self_al_dyn_false, (begin; new; rescue TypeError; :te; end)]
end
$nest_self_al_flag = true
class << NestSelfAlDyn
  class << self
    if $nest_self_al_flag
      alias new foo
    end
  end
  p [:nest_self_al_dyn_true, new]
end

class NestSelfDMFalse; end
class << NestSelfDMFalse
  class << self
    if false
      define_method(:new) { :from_dm }
    end
  end
  p [:nest_self_dm_false, (begin; new; rescue TypeError; :te; end)]
end

class NestSelfDMDyn; end
$nest_self_dm_flag = false
class << NestSelfDMDyn
  class << self
    if $nest_self_dm_flag
      define_method(:new) { :from_dm_dyn }
    end
  end
  p [:nest_self_dm_dyn_false, (begin; new; rescue TypeError; :te; end)]
end
$nest_self_dm_flag = true
class << NestSelfDMDyn
  class << self
    if $nest_self_dm_flag
      define_method(:new) { :from_dm_dyn }
    end
  end
  p [:nest_self_dm_dyn_true, new]
end

class NestSelfAlDef; end
def run_nest_self_al_def
  class << NestSelfAlDef
    new
  end
end
p [:nest_self_al_def_before, (begin; run_nest_self_al_def; rescue TypeError; :te; end)]
class << NestSelfAlDef
  class << self
    def foo = :from_al_def
    alias new foo
  end
end
p [:nest_self_al_def_after, run_nest_self_al_def]

class NestSelfAMDef; end
def run_nest_self_am_def
  class << NestSelfAMDef
    new
  end
end
p [:nest_self_am_def_before, (begin; run_nest_self_am_def; rescue TypeError; :te; end)]
class << NestSelfAMDef
  class << self
    def foo = :from_am_def
    alias_method :new, :foo
  end
end
p [:nest_self_am_def_after, run_nest_self_am_def]

class NestSelfDMDef; end
def run_nest_self_dm_def
  class << NestSelfDMDef
    new
  end
end
p [:nest_self_dm_def_before, (begin; run_nest_self_dm_def; rescue TypeError; :te; end)]
class << NestSelfDMDef
  class << self
    define_method(:new) { :from_dm_def }
  end
end
p [:nest_self_dm_def_after, run_nest_self_dm_def]

# 21. Unconditional include/prepend inside nested `class << self` with deferred call
class NestSelfIncDef; end
def run_nest_self_inc_def
  class << NestSelfIncDef
    new
  end
end
p [:nest_self_inc_def_before, (begin; run_nest_self_inc_def; rescue TypeError; :te; end)]
class << NestSelfIncDef
  class << self
    include NestSelfMInc
  end
end
p [:nest_self_inc_def_after, (begin; run_nest_self_inc_def; rescue TypeError; :te; end)]

class NestSelfPrepDef; end
def run_nest_self_prep_def
  class << NestSelfPrepDef
    new
  end
end
p [:nest_self_prep_def_before, (begin; run_nest_self_prep_def; rescue TypeError; :te; end)]
class << NestSelfPrepDef
  class << self
    prepend NestSelfMInc
  end
end
p [:nest_self_prep_def_after, (begin; run_nest_self_prep_def; rescue TypeError; :te; end)]

# 22. Receiver-qualified `Other.include(MInc)` inside nested `class << self`
class NestSelfOther; end
class NestSelfOtherK; end
class << NestSelfOtherK
  class << self
    NestSelfOther.include(NestSelfMInc)
  end
  p [:nest_self_other_inc, (begin; new; rescue TypeError; :te; end)]
end
