# A Concern whose included block includes another Concern: the inner
# module's append_features and included block run on the includer.

module Concern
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
      @_included_block = block
    else
      super
    end
  end
end

module B
  extend Concern
  included do
    def bb = :bb
  end
  def b = :b
end

module C
  extend Concern
  included do
    include B
  end
  def c = b
end

class K
  include C
end

p K.new.c, K.new.bb
p K.ancestors.take(3)
