# const_defined? checks class/module presence flags at load point, matching
# defined?(Foo) and CRuby across plain headers, required files, nested classes,
# conditional headers, inherited vs own lookup, and value constants.

def check_late
  [Object.const_defined?(:LateClass), Object.const_defined?("LateClass"), Object.const_defined?(:LateMod)]
end

def check_class_val(k)
  k.const_defined?(:LateClass)
end

# 1. Plain top-level class & module before and after header
p [:late_before, check_late, check_class_val(Object), defined?(LateClass)]
class LateClass; end
module LateMod; end
p [:late_after, check_late, check_class_val(Object), defined?(LateClass)]

# 2. Required file (unconditional + conditional)
p [:req_before, Object.const_defined?(:ReqClass), Object.const_defined?(:ReqMod), Object.const_defined?(:CondReqClass)]
require_relative "const_defined_class_presence_lib"
p [:req_after, Object.const_defined?(:ReqClass), ReqMod.const_defined?(:Nested), Object.const_defined?(:CondReqClass)]
run_cond_req = ARGV.size > 99
require_relative "const_defined_class_presence_cond_lib" if run_cond_req
p [:req_cond_false, Object.const_defined?(:CondReqClass)]

# 3. Nested class in module before and after reopening
module M; end
inherit_t = ARGV.size >= 0
inherit_f = ARGV.size > 99
p [:m_before, M.const_defined?(:Inner), M.const_defined?(:Inner, false), M.const_defined?(:Inner, true),
   M.const_defined?(:Inner, inherit_t), M.const_defined?(:Inner, inherit_f)]
module M
  class Inner; end
end
p [:m_after, M.const_defined?(:Inner), M.const_defined?(:Inner, false), M.const_defined?(:Inner, true),
   M.const_defined?(:Inner, inherit_t), M.const_defined?(:Inner, inherit_f)]

# 4. Conditional class headers
flag_false = ARGV.size > 99
flag_true = ARGV.size >= 0
class CondFalse; end if flag_false
class CondTrue; end if flag_true
p [:cond, Object.const_defined?(:CondFalse), defined?(CondFalse),
   Object.const_defined?(:CondTrue), defined?(CondTrue)]

# 5. Inherited vs own lookup (including late shadowing)
class Parent
  class ShadowInner; end
end
class Sub < Parent; end
p [:sub_before,
   Sub.const_defined?(:ParentInner, false), Sub.const_defined?(:ParentInner, true),
   Sub.const_defined?(:ShadowInner, false), Sub.const_defined?(:ShadowInner, true)]
class Parent
  class ParentInner; end
end
p [:sub_mid,
   Sub.const_defined?(:ParentInner, false), Sub.const_defined?(:ParentInner, true),
   Sub.const_defined?(:ShadowInner, false), Sub.const_defined?(:ShadowInner, true)]
class Sub
  class ShadowInner; end
end
p [:sub_after,
   Sub.const_defined?(:ParentInner, false), Sub.const_defined?(:ParentInner, true),
   Sub.const_defined?(:ShadowInner, false), Sub.const_defined?(:ShadowInner, true)]

# 6. Value constant + class constant interaction
p [:val_before, Object.const_defined?(:LATE_VAL), Object.const_defined?(:MIXED),
   M.const_defined?(:MIXED, false), M.const_defined?(:MIXED, true)]
LATE_VAL = 42
MIXED = 1
p [:val_mid, Object.const_defined?(:LATE_VAL), Object.const_defined?(:MIXED),
   M.const_defined?(:MIXED, false), M.const_defined?(:MIXED, true)]
module M
  class MIXED; end
end
p [:val_after, Object.const_defined?(:LATE_VAL), Object.const_defined?(:MIXED),
   M.const_defined?(:MIXED, false), M.const_defined?(:MIXED, true)]

# 7. Path class builder
p [:builder_before, M.const_defined?(:Built), M.const_defined?(:Built, false)]
M::Built = Class.new do
  def self.ok = true
end
p [:builder_after, M.const_defined?(:Built), M.const_defined?(:Built, false)]

# 8. Overflow beyond 16 included modules with unset flagged constants/classes
module Inc1; X = 1 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc2; X = 2 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc3; X = 3 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc4; X = 4 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc5; X = 5 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc6; X = 6 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc7; X = 7 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc8; X = 8 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc9; X = 9 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc10; X = 10 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc11; X = 11 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc12; X = 12 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc13; X = 13 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc14; X = 14 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc15; X = 15 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc16; X = 16 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc17; X = 17 if ARGV.size > 99; class C; end if ARGV.size > 99; end
module Inc18; X = 18 if ARGV.size > 99; class C; end if ARGV.size > 99; end
class ManyIncHost
  include Inc1; include Inc2; include Inc3; include Inc4; include Inc5; include Inc6
  include Inc7; include Inc8; include Inc9; include Inc10; include Inc11; include Inc12
  include Inc13; include Inc14; include Inc15; include Inc16; include Inc17; include Inc18
end
p [:many_inc, ManyIncHost.const_defined?(:X), ManyIncHost.const_defined?(:C)]

# 9. Existing constant binding beside unexecuted conditional nested class, plus conditional Class.new
class ExistingAlias; end
module ValAndCond
  K = ExistingAlias
  class K; end if ARGV.size > 99
end
CondBld = Class.new { def hi = 1 } if ARGV.size > 99
p [:val_and_cond, ValAndCond.const_defined?(:K, false), ValAndCond.const_defined?(:K, true),
   Object.const_defined?(:CondBld), defined?(CondBld)]

# 10. Qualified const_defined? with inherited constant and conditional child header / late prefix
class ParentQual
  class QualK; end
end
class SubQual < ParentQual
  class QualK; end if ARGV.size > 99
end
p [:qual_inh, Object.const_defined?("SubQual::QualK"), Object.const_defined?("SubQual::QualK", true),
   Object.const_defined?("SubQual::QualK", false)]
p [:qual_prefix_before, Object.const_defined?("LatePrefix::Child")]
class LatePrefix
  class Child; end
end
p [:qual_prefix_after, Object.const_defined?("LatePrefix::Child")]

# 11. Runtime class value const_defined? when M::SharedK exists before top-level class SharedK
module SharedHolder
  class SharedK; end
end
class SharedSub
  include SharedHolder
end
class SharedOther; end
def has_shared_k(k)
  k.const_defined?(:SharedK)
end
p [:rt_val_before, has_shared_k(SharedHolder), has_shared_k(SharedSub),
   has_shared_k(Object), has_shared_k(SharedOther)]
class SharedK; end
p [:rt_val_after, has_shared_k(SharedHolder), has_shared_k(SharedSub),
   has_shared_k(Object), has_shared_k(SharedOther)]

# 12. Qualified const_defined? with conditional/late intermediate namespace shadow
class ParentNs
  class Ns
    class Child; end
  end
end
class SubNsA < ParentNs
  class Ns; end if ARGV.size > 99
end
class SubNsB < ParentNs
  class Ns; end if ARGV.size >= 0
end
class SubNsC < ParentNs
  class Ns < ParentNs::Ns; end if ARGV.size > 99
end
class SubNsD < ParentNs
  class Ns < ParentNs::Ns; end if ARGV.size >= 0
end
class SubNsF < ParentNs
  if false
    class Ns < ParentNs::Ns; end
  end
end
p [:qual_shadow_cond,
   Object.const_defined?("SubNsA::Ns::Child"), Object.const_defined?("SubNsA::Ns::Child", false),
   Object.const_defined?("SubNsB::Ns::Child"), Object.const_defined?("SubNsB::Ns::Child", false),
   Object.const_defined?("SubNsC::Ns::Child"), Object.const_defined?("SubNsC::Ns::Child", false),
   Object.const_defined?("SubNsD::Ns::Child"), Object.const_defined?("SubNsD::Ns::Child", false),
   Object.const_defined?("SubNsF::Ns::Child"), Object.const_defined?("SubNsF::Ns::Child", false)]
class SubNsE < ParentNs; end
p [:qual_shadow_before, Object.const_defined?("SubNsE::Ns::Child")]
class SubNsE
  class Ns; end
end
p [:qual_shadow_after, Object.const_defined?("SubNsE::Ns::Child")]

