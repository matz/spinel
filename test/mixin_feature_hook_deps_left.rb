# A concern's dependency still reaches a class whose mixin of the concern is left
# unspliced (two modules in one include).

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

module Dep
  extend Concern
  def dep = :dep
end

module Other
  def other = :other
end

module Bh
  extend Concern
  include Dep
  def bh = :bh
end

class A
  include Bh, Other
end

p A.new.bh, A.new.dep, A.new.other
p A.include?(Dep), A.include?(Bh)
