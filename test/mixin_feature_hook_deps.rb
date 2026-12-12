# append_features as ActiveSupport::Concern writes it: a concern mixed into a concern is
# kept as a dependency and mixed into the class ahead of it, ClassMethods extends the
# class, and the included block runs as the class's.

module Concern
  class MultipleIncludedBlocks < StandardError
    def initialize
      super "Cannot define multiple 'included' blocks for a Concern"
    end
  end

  def self.extended(base)
    base.instance_variable_set(:@_dependencies, [])
  end

  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
      base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    end
  end

  def included(base = nil, &block)
    if base.nil?
      if instance_variable_defined?(:@_included_block)
        raise MultipleIncludedBlocks
      else
        @_included_block = block
      end
    else
      super
    end
  end
end

# no dependency, no ClassMethods, no block
module Plain
  extend Concern
  def plain = :plain
end

module Base
  extend Concern
  module ClassMethods
    def base_cm = [:base_cm, name]
  end
  included do
    def from_base = :from_base
  end
  def base = :base
end

# one dependency
module Mid
  extend Concern
  include Base
  module ClassMethods
    def mid_cm = [:mid_cm, name]
  end
  included do
    def from_mid = :from_mid
  end
  def mid = :mid
end

# a dependency with one of its own, and a second one
module Top
  extend Concern
  include Mid
  include Plain
  included do
    def from_top = :from_top
  end
  def top = :top
end

class A
  include Plain
end

class B
  include Mid
end

class C
  include Top
end

# two concerns that share a dependency: it is mixed in once
class D
  include Base
  include Mid
end

# a subclass that includes again
class E < B
  include Mid
end

p A.ancestors.take(2), A.new.plain
p B.ancestors.take(3), B.new.mid, B.new.base, B.new.from_mid, B.new.from_base
p B.mid_cm, B.base_cm
p C.ancestors.take(5), C.new.top, C.new.plain, C.new.from_top, C.new.from_mid, C.new.from_base
p C.base_cm, C.mid_cm
p D.ancestors.take(3), D.base_cm, D.mid_cm, D.new.from_mid
p E.ancestors.take(4), E.ancestors.count(Mid), E.mid_cm
p Mid.instance_variable_get(:@_dependencies), Top.instance_variable_get(:@_dependencies), Plain.instance_variable_get(:@_dependencies)
p A.respond_to?(:base_cm), (A.new.from_base rescue :none)
