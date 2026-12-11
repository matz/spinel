# Overridden Array#each prevents unrolling the dependency loop.

module ArrayEachConcern
  def self.extended(base)
    base.instance_variable_set(:@_ae_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_ae_deps)
      base.instance_variable_get(:@_ae_deps) << self
      false
    else
      return false if base < self
      @_ae_deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end

module ArrayEachDep
  extend ArrayEachConcern
  module ClassMethods
    def ae_dep_cm = :ae_dep_cm
  end
end

module ArrayEachMid
  extend ArrayEachConcern
  include ArrayEachDep
  module ClassMethods
    def ae_mid_cm = :ae_mid_cm
  end
end

class Array
  def each = self
end

class ArrayEachA
  include ArrayEachMid
end

p ArrayEachA.respond_to?(:ae_dep_cm)
