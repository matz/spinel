# Module hooks and class-level calls must respect instance_variable_get,
# instance_variable_set, and instance_variable_defined? overrides, including
# super passthrough, while plain @ivar reads and unoverridden modules read
# the module's slots directly.

# 1. Direct override in append_features (plain override and plain @mark)
module DirectFeature
  @mark = :stored
  def self.instance_variable_get(name) = :override
  def self.append_features(base)
    p [:direct, instance_variable_get(:@mark), self.instance_variable_get(:@mark), @mark]
    super
  end
end

class DirectTarget
  include DirectFeature
end
p [:direct_const, DirectFeature.instance_variable_get(:@mark)]

# 2. Direct override with super passthrough in append_features, prepend_features, extend_object
module SuperFeature
  @mark = :stored_super
  def self.instance_variable_get(name) = [:wrap, super]
  def self.append_features(base)
    p [:append_super, instance_variable_get(:@mark)]
    super
  end
  def self.prepend_features(base)
    p [:prepend_super, instance_variable_get(:@mark)]
    super
  end
  def self.extend_object(base)
    p [:extend_super, instance_variable_get(:@mark)]
    super
  end
end

class SuperIncTarget
  include SuperFeature
end
class SuperPrepTarget
  prepend SuperFeature
end
class SuperExtTarget
  extend SuperFeature
end
p [:super_const, SuperFeature.instance_variable_get(:@mark)]

# 3. Extended module override (custom value, super passthrough, and chained extends)
module HelperConst
  def instance_variable_get(name) = [:from_helper, name]
end

module ExtConstFeature
  extend HelperConst
  @mark = :stored_ext
  def self.append_features(base)
    p [:ext_const, instance_variable_get(:@mark)]
    super
  end
end

class ExtConstTarget
  include ExtConstFeature
end

module ChainA
  def instance_variable_get(name) = [:A, super]
end

module ChainB
  def instance_variable_get(name) = [:B, super]
end

module ChainFeature
  extend ChainA
  extend ChainB
  @mark = :chained_val
  def self.append_features(base)
    p [:chain, instance_variable_get(:@mark)]
    super
  end
end

class ChainTarget
  include ChainFeature
end

# 4. Prepended singleton module with super passthrough
module PrepGuard
  def instance_variable_get(name) = [:prep, super]
end

module PrepFeature
  singleton_class.prepend(PrepGuard)
  @mark = :prep_val
  def self.included(base)
    p [:prep_inc, instance_variable_get(:@mark)]
  end
end

class PrepTarget
  include PrepFeature
end

# 5. Extended feature-hook module (Concern-style) with extending module override + super
module ConcernBase
  def append_features(base)
    p [:concern, instance_variable_get(:@mark)]
    super
  end
end

module ConcernUser
  extend ConcernBase
  @mark = :concern_val
  def self.instance_variable_get(name) = [:concern_wrap, super]
end

class ConcernTarget
  include ConcernUser
end

# 6. No override on an unrelated module still works beside overrides elsewhere
module PlainFeature
  @mark = :plain_val
  def self.append_features(base)
    p [:plain_append, instance_variable_get(:@mark), instance_variable_defined?(:@mark), instance_variable_defined?(:@nope)]
    super
  end
  def self.included(base)
    p [:plain_included, instance_variable_get(:@mark)]
  end
end

class PlainTarget
  include PlainFeature
end
p [:plain_const, PlainFeature.instance_variable_get(:@mark)]

# 7. instance_variable_set and instance_variable_defined? overrides with super passthrough
module SetDefFeature
  @mark = :initial
  def self.instance_variable_set(name, val)
    [:set_wrap, super]
  end
  def self.instance_variable_defined?(name)
    [:def_wrap, super]
  end
  def self.append_features(base)
    p [:before_set, instance_variable_defined?(:@mark), instance_variable_defined?(:@missing)]
    p [:do_set, instance_variable_set(:@mark, :updated)]
    p [:after_set, @mark, instance_variable_defined?(:@mark)]
    super
  end
end

class SetDefTarget
  include SetDefFeature
end

# 8. Class inheritance: super reads the receiving subclass's own ivar slot
class BaseCls
  @tag = :base_tag
  def self.instance_variable_get(name) = [:base_wrap, super]
end

class SubCls < BaseCls
  @tag = :sub_tag
end

p [:cls_inherit, BaseCls.instance_variable_get(:@tag), SubCls.instance_variable_get(:@tag)]

# 9. Error handling in super passthrough: invalid ivar name, non-name, wrong arity
module ErrFeature
  @mark = :err_val
  def self.instance_variable_get(name)
    if name == :wrong_arity
      super()
    else
      super
    end
  end
end

p [:err_name, (ErrFeature.instance_variable_get(:bad) rescue $!.class)]
p [:err_type, (ErrFeature.instance_variable_get(123) rescue $!.class)]
p [:err_arity, (ErrFeature.instance_variable_get(:wrong_arity) rescue $!.class)]
p [:err_ok, ErrFeature.instance_variable_get("@mark")]

# 10. define_singleton_method, alias_method, private_class_method, and undef in append_features
module DsmFeature
  @mark = :dsm_stored
  define_singleton_method(:instance_variable_get) { |name| [:dsm, name] }
  def self.append_features(base)
    p [:dsm_hook, instance_variable_get(:@mark)]
    super
  end
end

module AliasFeature
  @mark = :alias_stored
  def self.my_get(name) = [:aliased, name]
  class << self
    alias_method :instance_variable_get, :my_get
  end
  def self.append_features(base)
    p [:alias_hook, instance_variable_get(:@mark)]
    super
  end
end

module PrivFeature
  @mark = :priv_stored
  def self.instance_variable_get(name) = [:priv, super]
  private_class_method :instance_variable_get
  def self.append_features(base)
    p [:priv_hook, instance_variable_get(:@mark), self.instance_variable_get(:@mark)]
    super
  end
end

class MetaTarget
  include DsmFeature
  include AliasFeature
  include PrivFeature
end

# 11. class << self attr_accessor slot and widening/fresh set through super
module SgAttrFeature
  class << self
    attr_accessor :slot
  end
  self.slot = :sg_val
  @wide = :sym
  def self.instance_variable_get(name) = [:sg_get, super]
  def self.instance_variable_set(name, val) = [:sg_set, super]
  def self.instance_variable_defined?(name) = [:sg_def, super]
end

p SgAttrFeature.instance_variable_get(:@slot)
p SgAttrFeature.instance_variable_defined?(:@slot)
p SgAttrFeature.instance_variable_defined?(:@unset)
p SgAttrFeature.instance_variable_set(:@wide, 99)
p SgAttrFeature.instance_variable_get(:@wide)
p SgAttrFeature.instance_variable_set(:@fresh, "ok")
p SgAttrFeature.instance_variable_get(:@fresh)
p SgAttrFeature.instance_variable_defined?(:@fresh)

