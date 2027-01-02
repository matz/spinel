# A stored block read by a method a module is mixed in with, through a copy of
# that method's body, keeps its body. Each module stores under its own name.
module AliasReader
  def block = @aliased
end
module ByAlias
  def self.append_features(base)
    super
    base.class_eval(&@aliased) if instance_variable_defined?(:@aliased)
  end
  def self.keep(&block)
    @aliased = block
  end
  extend AliasReader
  class << self
    alias_method :kept, :block
  end
  keep { puts "by an alias" }
end

module SuperReader
  def block = @supered
end
module BySuper
  def self.append_features(base)
    super
    base.class_eval(&@supered) if instance_variable_defined?(:@supered)
  end
  def self.keep(&block)
    @supered = block
  end
  extend SuperReader
  def self.block = super
  keep { puts "by super" }
end

module FirstReader
  def block = @twice
end
module SecondReader
  def block = super
end
module ByTwoExtends
  def self.append_features(base)
    super
    base.class_eval(&@twice) if instance_variable_defined?(:@twice)
  end
  def self.keep(&block)
    @twice = block
  end
  extend FirstReader
  extend SecondReader
  keep { puts "by two extends" }
end

module BehindReader
  def block = @prepended
end
module FrontReader
  def block = super
end
module ByPrepend
  def self.append_features(base)
    super
    base.class_eval(&@prepended) if instance_variable_defined?(:@prepended)
  end
  def self.keep(&block)
    @prepended = block
  end
  extend BehindReader
  singleton_class.prepend(FrontReader)
  keep { puts "by a prepend" }
end

class Includer
  include ByAlias
  include BySuper
  include ByTwoExtends
  include ByPrepend
end

ByAlias.kept.call
BySuper.block.call
ByTwoExtends.block.call
ByPrepend.block.call
