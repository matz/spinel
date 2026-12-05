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
