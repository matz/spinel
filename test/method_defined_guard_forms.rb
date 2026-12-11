# Generalized *_method_defined? guards: if/unless/!/not/else/elsif, all four
# visibility predicates, 2-arg inherit=true/false/nil, explicit constant
# receivers (class body and top level), and safety around body mutators.

class VisBase
  def pub_m; :base_pub; end
  protected def prot_m; :base_prot; end
  private def priv_m; :base_priv; end
end

module IncMod
  def inc_m; :inc; end
end

module PreMod
  def pre_m; :pre; end
end

class VisSub < VisBase
  include IncMod
  prepend PreMod
  private :pub_m

  if public_method_defined?(:pub_m)
    def chk_pub_after_priv; :wrong_pub; end
  elsif private_method_defined?(:pub_m, false)
    def chk_pub_after_priv; :own_zsuper_priv; end
  else
    def chk_pub_after_priv; :wrong_else; end
  end

  if protected_method_defined?(:prot_m)
    def chk_prot_inh; :prot_yes; end
  else
    def chk_prot_inh; :prot_no; end
  end

  if protected_method_defined?(:prot_m, false)
    def chk_prot_own; :wrong; end
  else
    def chk_prot_own; :not_own; end
  end

  if !private_method_defined?(:priv_m)
    def chk_priv_neg; :wrong; end
  else
    def chk_priv_neg; :priv_present; end
  end

  unless !method_defined?(:prot_m)
    def chk_double_neg; :prot_is_md; end
  else
    def chk_double_neg; :wrong; end
  end

  if not method_defined?(:priv_m)
    def chk_not_priv; :priv_not_md; end
  else
    def chk_not_priv; :wrong; end
  end

  unless method_defined?(:inc_m, false)
    def chk_inc_own; :inc_not_own; end
  end

  unless method_defined?(:pre_m, nil)
    def chk_pre_own; :pre_not_own; end
  end

  if (method_defined?(:inc_m, true))
    def chk_inc_inh; :inc_inherited; end
  end

  if method_defined?(:missing_a)
    def chk_elsif; :a; end
  elsif method_defined?(:missing_b)
    def chk_elsif; :b; end
  elsif method_defined?(:pre_m)
    def chk_elsif; :pre; end
  else
    def chk_elsif; :none; end
  end

  if method_defined?(:missing_only)
  end
end

# Explicit constant receiver inside another class body and via alias
module Outer
  class Target
    def exists; :ok; end
  end
  Alias = Target
end

class Reader
  if Outer::Target.method_defined?(:exists)
    def from_path; :path_yes; end
  else
    def from_path; :path_no; end
  end

  unless Outer::Alias.method_defined?(:missing)
    def from_alias; :alias_missing; end
  end

  if ::String.public_method_defined?(:upcase, false)
    def str_own; :str_upcase_own; end
  end

  if ::String.method_defined?(:object_id, false)
    def str_obj_own; :wrong; end
  elsif ::String.method_defined?(:object_id, true)
    def str_obj_own; :str_obj_inherited; end
  end
end

# Top-level explicit constant receiver guards (user class + builtin)
class TopTarget
  def present; :top_yes; end
end

unless TopTarget.method_defined?(:added)
  class TopTarget
    def added; :top_added; end
  end
end

if TopTarget.method_defined?(:nope)
  TOP_PICK = :nope
elsif TopTarget.method_defined?(:added, false)
  TOP_PICK = :added_own
else
  TOP_PICK = :other
end

if String.method_defined?(:nonexistent_guard_m)
  STR_PICK = :bad
elsif String.method_defined?(:upcase, false)
  STR_PICK = :str_ok
else
  STR_PICK = :bad2
end

# Reopened builtin class with if/elsif/else and inherit=false
class String
  if method_defined?(:object_id, false)
    def pr7_builtin_chk; :wrong; end
  elsif public_method_defined?(:upcase, false)
    def pr7_builtin_chk; :builtin_ok; end
  else
    def pr7_builtin_chk; :wrong2; end
  end
end

# Guard when a class overrides method_defined? on its singleton (bare and explicit const)
class CustomPred
  def self.method_defined?(_m)
    false
  end
  def real; :real; end
  unless method_defined?(:real)
    def fallback_from_custom; :custom_ran; end
  end
end

unless CustomPred.method_defined?(:real)
  CUSTOM_CONST_RES = :custom_const_ran
else
  CUSTOM_CONST_RES = :wrong
end

# Reopened intermediate core ancestor (Enumerable) visible through subclass of Array
module Enumerable
  def pr7_enum_ext; :enum_ok; end
end

class MyArr < Array
  if method_defined?(:pr7_enum_ext)
    def chk_enum; :enum_yes; end
  else
    def chk_enum; :enum_no; end
  end
end

# Top-level private def visible via Object.private_method_defined?(..., false)
def pr7_top_priv; :tp; end

class ObjOwnChk
  if Object.private_method_defined?(:pr7_top_priv, false)
    def chk_top_priv; :top_priv_yes; end
  else
    def chk_top_priv; :top_priv_no; end
  end
end

# Trailing empty folded guard on builtin preserves nil return value
TRAILING_NIL = class String
  42
  if method_defined?(:nonexistent_trailing_xyz)
    :nope
  end
end

# Module guard before def must fold to false
module ModBeforeDef
  if ModBeforeDef.method_defined?(:later_m)
    BEFORE_DEF = :wrong
  else
    BEFORE_DEF = :absent_before_def
  end
  def later_m; :ok; end
end

# Class.class_eval def must be seen by Class.method_defined?
Class.class_eval { def pr7_class_eval_probe; :ce_ok; end }
if Class.method_defined?(:pr7_class_eval_probe)
  CLASS_EVAL_PICK = :ce_yes
else
  CLASS_EVAL_PICK = :ce_no
end

# Reopened builtin: own remove_method hides core own method, and included private method stays behind core own public method
module PrivSizeMod
  private
  def size; :priv_mod; end
end
class Array
  include PrivSizeMod
  if public_method_defined?(:size)
    ARR_SIZE_PUB = :arr_size_pub
  else
    ARR_SIZE_PUB = :arr_size_priv
  end
end

class String
  def bytesize; 99; end
  remove_method :bytesize
  if method_defined?(:bytesize, false)
    STR_RM_OWN = :still_own
  else
    STR_RM_OWN = :removed_own
  end
end

# Subclass remove_method clears own def but inherited lookup still sees Base
class RmBase
  def rm_m; :base; end
end
class RmChild < RmBase
  def rm_m; :child; end
  remove_method :rm_m
  if method_defined?(:rm_m)
    RM_INH = :sees_base
  else
    RM_INH = :missed_base
  end
  if method_defined?(:rm_m, false)
    RM_OWN = :still_own
  else
    RM_OWN = :removed_own
  end
end

# Object includes merged with top-level main includes (with included hook) in execution order
module ObjIncPub1
  def pr7_obj_merge1; :pub; end
end
module ObjIncPriv1
  private
  def pr7_obj_merge1; :priv; end
  def self.included(base); end
end
class Object
  include ObjIncPub1
end
include ObjIncPriv1
class ObjIncSub; end

OBJ_MERGE1 = []
if Object.public_method_defined?(:pr7_obj_merge1)
  OBJ_MERGE1 << :bad
else
  OBJ_MERGE1 << :ok
end
if String.public_method_defined?(:pr7_obj_merge1)
  OBJ_MERGE1 << :bad
else
  OBJ_MERGE1 << :ok
end
if ObjIncSub.public_method_defined?(:pr7_obj_merge1)
  OBJ_MERGE1 << :bad
else
  OBJ_MERGE1 << :ok
end
if BasicObject.public_method_defined?(:pr7_obj_merge1)
  OBJ_MERGE1 << :bad
else
  OBJ_MERGE1 << :ok
end
if Kernel.public_method_defined?(:pr7_obj_merge1)
  OBJ_MERGE1 << :bad
else
  OBJ_MERGE1 << :ok
end

module ObjIncPub2
  def pr7_obj_merge2; :pub; end
end
module ObjIncPriv2
  private
  def pr7_obj_merge2; :priv; end
  def self.included(base); end
end
include ObjIncPriv2
class Object
  include ObjIncPub2
end

OBJ_MERGE2 = []
if Object.public_method_defined?(:pr7_obj_merge2)
  OBJ_MERGE2 << :ok
else
  OBJ_MERGE2 << :bad
end
if String.public_method_defined?(:pr7_obj_merge2)
  OBJ_MERGE2 << :ok
else
  OBJ_MERGE2 << :bad
end
if ObjIncSub.public_method_defined?(:pr7_obj_merge2)
  OBJ_MERGE2 << :ok
else
  OBJ_MERGE2 << :bad
end

# Shared transitive module preserves first-insertion position when merging Object and main includes
module ObjSharedX1; def pr7_obj_shared1; :pub; end; end
module ObjSharedA1; private; def pr7_obj_shared1; :priv; end; end
module ObjSharedB1; include ObjSharedX1; def self.included(base); end; end
class Object; include ObjSharedX1; include ObjSharedA1; end
include ObjSharedB1

OBJ_SHARED1 = []
if Object.public_method_defined?(:pr7_obj_shared1)
  OBJ_SHARED1 << :bad
else
  OBJ_SHARED1 << :ok
end
if String.public_method_defined?(:pr7_obj_shared1)
  OBJ_SHARED1 << :bad
else
  OBJ_SHARED1 << :ok
end
if ObjIncSub.public_method_defined?(:pr7_obj_shared1)
  OBJ_SHARED1 << :bad
else
  OBJ_SHARED1 << :ok
end

module ObjSharedX2; def pr7_obj_shared2; :pub; end; end
module ObjSharedA2; private; def pr7_obj_shared2; :priv; end; end
module ObjSharedB2; include ObjSharedX2; def self.included(base); end; end
class Object; include ObjSharedA2; end
include ObjSharedB2

OBJ_SHARED2 = []
if Object.public_method_defined?(:pr7_obj_shared2)
  OBJ_SHARED2 << :ok
else
  OBJ_SHARED2 << :bad
end
if String.public_method_defined?(:pr7_obj_shared2)
  OBJ_SHARED2 << :ok
else
  OBJ_SHARED2 << :bad
end
if ObjIncSub.public_method_defined?(:pr7_obj_shared2)
  OBJ_SHARED2 << :ok
else
  OBJ_SHARED2 << :bad
end

s = VisSub.new
p s.chk_pub_after_priv
p s.chk_prot_inh
p s.chk_prot_own
p s.chk_priv_neg
p s.chk_double_neg
p s.chk_not_priv
p s.chk_inc_own
p s.chk_pre_own
p s.chk_inc_inh
p s.chk_elsif

r = Reader.new
p r.from_path
p r.from_alias
p r.str_own
p r.str_obj_own

t = TopTarget.new
p t.present
p t.added
p TOP_PICK
p STR_PICK
p "x".pr7_builtin_chk
p CustomPred.new.fallback_from_custom
p CUSTOM_CONST_RES
p MyArr.new.chk_enum
p ObjOwnChk.new.chk_top_priv
p TRAILING_NIL
p ModBeforeDef::BEFORE_DEF
p CLASS_EVAL_PICK
p Array::ARR_SIZE_PUB
p String::STR_RM_OWN
p [RmChild::RM_INH, RmChild::RM_OWN]
p [OBJ_MERGE1, OBJ_MERGE2]
p [OBJ_SHARED1, OBJ_SHARED2]
