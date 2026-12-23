# A Concern that includes another Concern (a dependency) and has an
# included block of its own, with ActiveSupport::Concern's prepend_features
# in the program: the class gets the methods of both included blocks.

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

  def prepend_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies).unshift self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.prepend(dep) }
      super
      base.singleton_class.prepend const_get(:ClassMethods) if const_defined?(:ClassMethods)
      base.class_eval(&@_prepended_block) if instance_variable_defined?(:@_prepended_block)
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

module Named
  extend Concern
  included do
    def label = "n:#{name}"
  end
  def name = @name
  def name=(v); @name = v; end
end

module Both
  extend Concern
  include Named
  included do
    def both = [label, :both]
  end
end

class User
  include Both
end

u = User.new.tap { |o| o.name = "ann" }
p u.label, u.both
