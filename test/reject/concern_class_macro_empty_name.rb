# spinel: reject-unsupported: (CallNode `public_send`)
# A send of the empty Symbol a class macro was called with: refused, and no loop looking the name up.
# A class macro a Concern's ClassMethods gives, called in the class body, whose blocks send a name they were given:
# the Concern's stored block puts a check beside computed sends, and the name stays the one the macro was called with.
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

module Configuration
  extend Concern
  module ClassMethods
    def add_config(name, meth)
      define_method(meth) do
        self.class.public_send(name)
      rescue NoMethodError => e
        e.class
      end
    end
  end
end
class Base
  def self.there = 1
  include Configuration
  add_config :"", :x
end
p Base.new.x
