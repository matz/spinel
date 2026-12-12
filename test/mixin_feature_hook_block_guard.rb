# Overriding instance_variable_defined? or NilClass#nil? must prevent folding
# guards that depend on those methods, while syntax `defined?(@x)` still folds.

class NilClass
  def nil? = false
end

module NilConcern
  def append_features(base)
    super
    base.class_eval(&@_nil_blk) if defined?(@_nil_blk)
  end

  def included(base = nil, &block)
    if base.nil?
      @_nil_blk = block
    else
      super
    end
  end
end

$nil_ran = false
module NilMod
  extend NilConcern
  included { $nil_ran = true }
end

class CNil
  include NilMod
end
p $nil_ran

$ivd_ran = false
module IvdMod
  def self.keep(&b); @ivd_blk = b; end
  keep { $ivd_ran = true }
  def self.instance_variable_defined?(_); false; end
  def self.append_features(base)
    super
    base.class_eval(&@ivd_blk) if instance_variable_defined?(:@ivd_blk)
  end
end

class CIvd
  include IvdMod
end
p $ivd_ran

# Undefining instance_variable_defined? must also decline folding/splicing
$ivd_undef_ran = false
module IvdUndefMod
  def self.keep(&b); @ivd_undef_blk = b; end
  keep { $ivd_undef_ran = true }
  class << self
    undef instance_variable_defined?
  end
  def self.append_features(base)
    super
    base.class_eval(&@ivd_undef_blk) if instance_variable_defined?(:@ivd_undef_blk)
  end
end

begin
  class CIvdUndef
    include IvdUndefMod
  end
rescue NoMethodError
end
p $ivd_undef_ran

# Syntax `defined?(@x)` still folds even when `instance_variable_defined?` is overridden
$def_ran = false
module DefSyntaxMod
  def self.keep(&b); @def_blk = b; end
  keep { $def_ran = true }
  def self.append_features(base)
    super
    base.class_eval(&@def_blk) if defined?(@def_blk)
  end
end

class CDefSyntax
  include DefSyntaxMod
end
p $def_ran
