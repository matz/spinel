# Generated Struct subclass singleton APIs (members, [], keyword_init?, new,
# inspect) shadow inherited singleton methods on a parent Struct subclass, both
# via explicit receiver and bare self calls, while preserving unrelated parent
# methods, explicit overrides on the generated class or descendants, and undef.
class Opts < Struct
  def self.members = [:parent]
  def self.keyword_init? = :parent_kw
  def self.[](*a) = [:parent_aref, a]
  def self.new(*a, **kw, &b)
    return super if self == Opts
    [:parent_new, a]
  end
  def self.allocate = :parent_alloc
  def self.inspect = "PARENT_INSPECT"
  def self.unrelated = :from_parent
  def self.report_members = members
  def self.report_kw = keyword_init?
  def self.report_aref = self[42]
  def self.report_new = new(42)
  def self.report_alloc = allocate
  def self.report_inspect = inspect
end

rec_arg = nil
Sub = Opts.new(:a) { |r| rec_arg = [r == self, r.members] }
p block_arg: rec_arg
p members: Sub.members, bare_members: Sub.report_members
p kw: Sub.keyword_init?, bare_kw: Sub.report_kw
p aref: Sub[1], bare_aref: Sub.report_aref
p new_call: Sub.new(1), bare_new: Sub.report_new
p alloc: Sub.allocate, bare_alloc: Sub.report_alloc
p inspect_call: Sub.inspect, bare_inspect: Sub.report_inspect
p unrelated: Sub.unrelated
p method_members: Sub.method(:members).call

SubKw = Opts.new(:a, keyword_init: true)
p kw_true: [SubKw.keyword_init?, SubKw.report_kw, SubKw.inspect, SubKw.report_inspect]

module ExtM
  def members = [:ext]
end
SubExt = Opts.new(:a)
SubExt.extend(ExtM)
p ext_members: SubExt.members

module PrepM
  def members = [:prep, super]
end
SubPrep = Opts.new(:a)
SubPrep.singleton_class.prepend(PrepM)
p prep_members: SubPrep.members

class Child < Sub
  def self.members = [:child, super]
end
p child_members: Child.members

class ChildInherit < Sub; end
p child_inherit: [ChildInherit.members, ChildInherit.report_members, ChildInherit[7], ChildInherit.new(7)]

class OwnBase < Struct
  def self.members = [:parent]
end
SubOwn = OwnBase.new(:a)
def SubOwn.members = [:own, super]
p own_super: SubOwn.members

SubUndef = Opts.new(:a)
SubUndef.singleton_class.undef_method(:members)
p sub_undef: [SubUndef.respond_to?(:members), (begin; SubUndef.members; rescue NameError => e; e.class; end)]

class ParentUndef < Struct
  def self.members = [:parent]
  singleton_class.undef_method(:members)
end
SubAfterParentUndef = ParentUndef.new(:a)
p parent_undef_shadowed: [SubAfterParentUndef.respond_to?(:members), SubAfterParentUndef.members]

def pred_row(cls, name)
  sc = cls.singleton_class
  [
    sc.method_defined?(name),
    sc.method_defined?(name, false),
    sc.public_method_defined?(name),
    sc.public_method_defined?(name, false),
    sc.private_method_defined?(name),
    sc.private_method_defined?(name, false),
    sc.protected_method_defined?(name),
    sc.protected_method_defined?(name, false),
    cls.respond_to?(name),
    cls.respond_to?(name, true),
  ]
end

GEN_NAMES = [:members, :keyword_init?, :[], :new, :inspect, :allocate]

p sub_preds: GEN_NAMES.map { |n| [n, pred_row(Sub, n)] }
p child_inherit_preds: GEN_NAMES.map { |n| [n, pred_row(ChildInherit, n)] }
p parent_undef_preds: pred_row(SubAfterParentUndef, :members)

SubUndefAll = Opts.new(:a)
[:members, :keyword_init?, :[], :new, :inspect].each { |n| SubUndefAll.singleton_class.undef_method(n) }
class ChildUndefAll < SubUndefAll; end
p sub_undef_all_preds: GEN_NAMES.map { |n| [n, pred_row(SubUndefAll, n)] }
p child_undef_all_preds: GEN_NAMES.map { |n| [n, pred_row(ChildUndefAll, n)] }

SubPriv = Opts.new(:a)
SubPriv.singleton_class.class_eval { private :members }
SubProt = Opts.new(:a)
SubProt.singleton_class.class_eval { protected :members }
p sub_priv_preds: pred_row(SubPriv, :members)
p sub_prot_preds: pred_row(SubProt, :members)

module PrepPriv
  private
  def members = [:prep_priv]
end
SubPrepPriv = Opts.new(:a)
SubPrepPriv.singleton_class.prepend(PrepPriv)
p sub_prep_priv_preds: pred_row(SubPrepPriv, :members)

module PrepUndef
  def members = [:x]
  undef_method :members
end
SubPrepUndef = Opts.new(:a)
SubPrepUndef.singleton_class.prepend(PrepUndef)
p sub_prep_undef_preds: pred_row(SubPrepUndef, :members)

DataRec = Data.define(:a)
class ChildData < DataRec; end
DataUndef = Data.define(:a)
[:members, :[], :new, :inspect].each { |n| DataUndef.singleton_class.undef_method(n) }
class ChildDataUndef < DataUndef; end
p data_preds: GEN_NAMES.map { |n| [n, pred_row(DataRec, n)] }
p child_data_preds: GEN_NAMES.map { |n| [n, pred_row(ChildData, n)] }
p data_undef_preds: GEN_NAMES.map { |n| [n, pred_row(DataUndef, n)] }
p child_data_undef_preds: GEN_NAMES.map { |n| [n, pred_row(ChildDataUndef, n)] }

class Module
  private
  def members = :mod_priv
end
p after_mod_priv: [
  pred_row(Sub, :members),
  pred_row(ChildInherit, :members),
  pred_row(DataRec, :members),
  pred_row(SubUndefAll, :members),
  pred_row(DataUndef, :members),
]
